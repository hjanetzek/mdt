//
// drmdisplay.cpp
//
#include "drmdisplay.h"
#include "hostdisplay.h"
#include "hostapp.h"
#include "ili9341emu.h"
#include <Arduino.h>
#include <circle/logger.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <algorithm>

LOGMODULE ("drm");

static const int CanvasWidth = CILI9341Emulator::NativeWidth;
static const int CanvasHeight = CILI9341Emulator::NativeHeight;

static inline uint32_t ToXRGB (uint16_t v)
{
	uint32_t r = (v >> 11) & 0x1F, g = (v >> 5) & 0x3F, b = v & 0x1F;
	return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

CHostDRM::CHostDRM (CMDTInput *pInput)
:	m_pInput (pInput),
	m_nRotate (0)
{
}

CHostDRM::~CHostDRM (void)
{
	if (m_nFD >= 0)
	{
		for (TBuffer &Buf : m_Buf)
		{
			if (Buf.pPixels)
			{
				munmap (Buf.pPixels, m_nPanelSize);
			}
		}
	}
	if (m_nTouchFD >= 0)
	{
		close (m_nTouchFD);
	}
	if (m_nFD >= 0)
	{
		close (m_nFD);
	}
	if (m_pFB)
	{
		munmap (m_pFB, m_nFBSize);
	}
	if (m_nFBFD >= 0)
	{
		close (m_nFBFD);
	}
}

bool CHostDRM::Initialize (const char *pDisplay, unsigned nRotate, const char *pTouch, int nControls)
{
	m_nRotate = nRotate;

	int w, h;
	if (sscanf (pDisplay, "drm-sim:%dx%d", &w, &h) == 2 && w > 0 && h > 0)
	{
		m_nPanelWidth = w;
		m_nPanelHeight = h;
		m_nPitch = w * 4;
		m_SimPanel.assign ((size_t) w * h, 0);
		m_pPanel = m_SimPanel.data ();
		LOGNOTE ("Simulated panel %dx%d", w, h);
	}
	else if (strncmp (pDisplay, "fb", 2) == 0)
	{
		if (!OpenFB (pDisplay[2] == ':' ? pDisplay + 3 : nullptr))
		{
			return false;
		}
	}
	else if (!OpenDRM (strncmp (pDisplay, "drm:", 4) == 0 ? pDisplay + 4 : "/dev/dri/card0"))
	{
		return false;
	}

	// DEVICE[:flip-x][:flip-y][:swap-xy]: how the device's axes map to the panel
	std::string Touch = pTouch ? pTouch : "none";
	for (size_t nColon; (nColon = Touch.rfind (':')) != std::string::npos; )
	{
		std::string Flag = Touch.substr (nColon + 1);
		if (Flag == "flip-x")		m_bTouchFlipX = true;
		else if (Flag == "flip-y")	m_bTouchFlipY = true;
		else if (Flag == "swap-xy")	m_bTouchSwapXY = true;
		else
		{
			LOGWARN ("--touch: unknown :%s (flip-x, flip-y, swap-xy)", Flag.c_str ());
		}
		Touch.resize (nColon);
	}
	if (Touch != "none")
	{
		OpenTouch (Touch.c_str ());
	}
	// by default the controls beside the canvas only with a touch screen they
	// fit on (not on a panel of the canvas' size: the Zynthian V4's)
	int nPanelWidth = m_nRotate == 90 || m_nRotate == 270 ? m_nPanelHeight : m_nPanelWidth;
	m_bControls = nControls > 0 || (nControls < 0 && m_nTouchFD >= 0
					&& nPanelWidth >= CanvasWidth + 2 * CHostControls::MinMargin);

	Layout ();

	return true;
}

// the first connected connector with modes, its preferred mode, a CRTC for it,
// a dumb buffer in that mode, set once
bool CHostDRM::OpenDRM (const char *pCard)
{
	m_nFD = open (pCard, O_RDWR | O_CLOEXEC);
	if (m_nFD < 0)
	{
		LOGERR ("%s: %s", pCard, strerror (errno));

		return false;
	}

	drmModeRes *pRes = drmModeGetResources (m_nFD);
	if (!pRes)
	{
		LOGERR ("%s: no KMS resources", pCard);

		return false;
	}

	drmModeConnector *pConn = nullptr;
	for (int i = 0; i < pRes->count_connectors && !pConn; i++)
	{
		drmModeConnector *p = drmModeGetConnector (m_nFD, pRes->connectors[i]);
		if (p && p->connection == DRM_MODE_CONNECTED && p->count_modes > 0)
		{
			pConn = p;
		}
		else if (p)
		{
			drmModeFreeConnector (p);
		}
	}
	if (!pConn)
	{
		LOGERR ("%s: no connected display", pCard);
		drmModeFreeResources (pRes);

		return false;
	}

	drmModeModeInfo Mode = pConn->modes[0];
	for (int i = 0; i < pConn->count_modes; i++)
	{
		if (pConn->modes[i].type & DRM_MODE_TYPE_PREFERRED)
		{
			Mode = pConn->modes[i];
			break;
		}
	}

	// the encoder's CRTC, else the first one an encoder of the connector can drive
	uint32_t nCRTC = 0;
	if (pConn->encoder_id)
	{
		drmModeEncoder *pEnc = drmModeGetEncoder (m_nFD, pConn->encoder_id);
		if (pEnc)
		{
			nCRTC = pEnc->crtc_id;
			drmModeFreeEncoder (pEnc);
		}
	}
	for (int e = 0; e < pConn->count_encoders && !nCRTC; e++)
	{
		drmModeEncoder *pEnc = drmModeGetEncoder (m_nFD, pConn->encoders[e]);
		if (!pEnc)
		{
			continue;
		}
		for (int c = 0; c < pRes->count_crtcs && !nCRTC; c++)
		{
			if (pEnc->possible_crtcs & (1U << c))
			{
				nCRTC = pRes->crtcs[c];
			}
		}
		drmModeFreeEncoder (pEnc);
	}
	m_nConnector = pConn->connector_id;
	drmModeFreeConnector (pConn);
	drmModeFreeResources (pRes);
	if (!nCRTC)
	{
		LOGERR ("%s: no CRTC for the display", pCard);

		return false;
	}
	m_nCRTC = nCRTC;

	m_nPanelWidth = Mode.hdisplay;
	m_nPanelHeight = Mode.vdisplay;

	const char *pFlip = getenv ("MDT_DRM_FLIP");
	m_bFlip = !(pFlip && pFlip[0] == '0');
	for (unsigned b = 0; b < (m_bFlip ? 2U : 1U); b++)
	{
		drm_mode_create_dumb Create = {};
		Create.width = m_nPanelWidth;
		Create.height = m_nPanelHeight;
		Create.bpp = 32;
		if (drmIoctl (m_nFD, DRM_IOCTL_MODE_CREATE_DUMB, &Create) != 0)
		{
			LOGERR ("dumb buffer: %s", strerror (errno));

			return false;
		}
		m_Buf[b].nHandle = Create.handle;
		m_nPitch = Create.pitch;
		m_nPanelSize = Create.size;
		if (drmModeAddFB (m_nFD, m_nPanelWidth, m_nPanelHeight, 24, 32, m_nPitch, Create.handle, &m_Buf[b].nFB) != 0)
		{
			LOGERR ("framebuffer: %s", strerror (errno));

			return false;
		}
		drm_mode_map_dumb Map = {};
		Map.handle = Create.handle;
		if (drmIoctl (m_nFD, DRM_IOCTL_MODE_MAP_DUMB, &Map) != 0)
		{
			LOGERR ("map: %s", strerror (errno));

			return false;
		}
		void *p = mmap (nullptr, m_nPanelSize, PROT_READ | PROT_WRITE, MAP_SHARED, m_nFD, Map.offset);
		if (p == MAP_FAILED)
		{
			LOGERR ("mmap: %s", strerror (errno));

			return false;
		}
		m_Buf[b].pPixels = static_cast<uint32_t *> (p);
		memset (p, 0, m_nPanelSize);
	}
	// buffer 0 on the panel; drawn into: buffer 1 (flips) or 0 (one buffer)
	m_nHandle = m_Buf[0].nHandle;
	m_nFB = m_Buf[0].nFB;
	m_nBack = m_bFlip ? 1 : 0;
	m_pPanel = m_Buf[m_nBack].pPixels;
	m_Mode = Mode;

	if (drmModeSetCrtc (m_nFD, m_nCRTC, m_nFB, 0, 0, &m_nConnector, 1, &Mode) != 0)
	{
		LOGERR ("set mode %dx%d: %s (another program owns the display?)", m_nPanelWidth,
			m_nPanelHeight, strerror (errno));

		return false;
	}
	LOGNOTE ("%s: %dx%d@%u, %s (pitch %u)", pCard, m_nPanelWidth, m_nPanelHeight,
		 Mode.vrefresh, m_bFlip ? "two dumb buffers, page flips" : "one dumb buffer", m_nPitch);

	return true;
}

// a framebuffer device: the panel is m_SimPanel (XRGB8888), its changed
// areas go to the mapped device at Flush() (fbtft: deferred I/O sends the
// written pages to the panel, at its fps)
bool CHostDRM::OpenFB (const char *pDevice)
{
	std::string Device;
	if (pDevice)
	{
		Device = pDevice;
	}
	else
	{
		// fbtft drivers are named fb_<controller>, e.g. fb_ili9486
		for (int i = 0; i < 8 && Device.empty (); i++)
		{
			char Path[64], Name[64] = "";
			snprintf (Path, sizeof Path, "/sys/class/graphics/fb%d/name", i);
			if (FILE *pFile = fopen (Path, "r"))
			{
				if (fgets (Name, sizeof Name, pFile) && strncmp (Name, "fb_", 3) == 0)
				{
					Device = "/dev/fb" + std::to_string (i);
				}
				fclose (pFile);
			}
		}
		if (Device.empty ())
		{
			Device = "/dev/fb0";
		}
	}

	m_nFBFD = open (Device.c_str (), O_RDWR | O_CLOEXEC);
	if (m_nFBFD < 0)
	{
		LOGERR ("%s: %s (group video?)", Device.c_str (), strerror (errno));

		return false;
	}
	fb_var_screeninfo Var = {};
	fb_fix_screeninfo Fix = {};
	if (ioctl (m_nFBFD, FBIOGET_VSCREENINFO, &Var) != 0 || ioctl (m_nFBFD, FBIOGET_FSCREENINFO, &Fix) != 0)
	{
		LOGERR ("%s: not a framebuffer: %s", Device.c_str (), strerror (errno));

		return false;
	}
	if (   (Var.bits_per_pixel != 16 && Var.bits_per_pixel != 32)
	    || (Var.bits_per_pixel == 16 && (Var.red.offset != 11 || Var.green.offset != 5 || Var.blue.offset != 0)))
	{
		LOGERR ("%s: %u bits per pixel (red at %u): only RGB565 and XRGB8888", Device.c_str (),
			Var.bits_per_pixel, Var.red.offset);

		return false;
	}
	m_nFBBits = Var.bits_per_pixel;
	m_nFBPitch = Fix.line_length;
	m_nFBSize = Fix.smem_len;
	void *p = mmap (nullptr, m_nFBSize, PROT_READ | PROT_WRITE, MAP_SHARED, m_nFBFD, 0);
	if (p == MAP_FAILED)
	{
		LOGERR ("%s: mmap: %s", Device.c_str (), strerror (errno));

		return false;
	}
	m_pFB = static_cast<uint8_t *> (p);

	m_nPanelWidth = Var.xres;
	m_nPanelHeight = Var.yres;
	m_nPitch = m_nPanelWidth * 4;
	m_SimPanel.assign ((size_t) m_nPanelWidth * m_nPanelHeight, 0);
	m_pPanel = m_SimPanel.data ();
	char Id[sizeof Fix.id + 1] = "";
	memcpy (Id, Fix.id, sizeof Fix.id);
	m_FBName = Device + " (" + Id + ")";
	LOGNOTE ("%s: %dx%d, %u bits per pixel", m_FBName.c_str (), m_nPanelWidth, m_nPanelHeight, m_nFBBits);

	return true;
}

void CHostDRM::CopyToFB (const TClip &Clip)
{
	const unsigned x2 = std::min<unsigned> (Clip.x2, m_nPanelWidth);
	const unsigned y2 = std::min<unsigned> (Clip.y2, m_nPanelHeight);
	for (unsigned y = Clip.y1; y < y2; y++)
	{
		const uint32_t *pSrc = m_pPanel + (size_t) y * m_nPanelWidth;
		uint8_t *pRow = m_pFB + (size_t) y * m_nFBPitch;
		if (m_nFBBits == 32)
		{
			memcpy (pRow + Clip.x1 * 4, pSrc + Clip.x1, (x2 - Clip.x1) * 4);
			continue;
		}
		uint16_t *pDst = reinterpret_cast<uint16_t *> (pRow);
		for (unsigned x = Clip.x1; x < x2; x++)
		{
			uint32_t c = pSrc[x];
			pDst[x] = (c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F);
		}
	}
}

// a multitouch device (ABS_MT_POSITION_X), else a single-touch one (ABS_X
// with BTN_TOUCH); "auto": the first such /dev/input/event*
bool CHostDRM::OpenTouch (const char *pTouch)
{
	auto Probe = [this] (const char *pPath) -> bool
	{
		int fd = open (pPath, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
		{
			return false;
		}
		unsigned long Abs[(ABS_MAX + 1) / (8 * sizeof (long)) + 1] = {};
		unsigned long Keys[(KEY_MAX + 1) / (8 * sizeof (long)) + 1] = {};
		ioctl (fd, EVIOCGBIT (EV_ABS, sizeof Abs), Abs);
		ioctl (fd, EVIOCGBIT (EV_KEY, sizeof Keys), Keys);
		auto Bit = [] (const unsigned long *p, int n) { return (p[n / (8 * sizeof (long))] >> (n % (8 * sizeof (long)))) & 1; };
		bool bMT = Bit (Abs, ABS_MT_POSITION_X) && Bit (Abs, ABS_MT_POSITION_Y);
		bool bST = Bit (Abs, ABS_X) && Bit (Abs, ABS_Y) && Bit (Keys, BTN_TOUCH);
		if (!bMT && !bST)
		{
			close (fd);

			return false;
		}
		input_absinfo X = {}, Y = {};
		ioctl (fd, EVIOCGABS (bMT ? ABS_MT_POSITION_X : ABS_X), &X);
		ioctl (fd, EVIOCGABS (bMT ? ABS_MT_POSITION_Y : ABS_Y), &Y);
		char Name[128] = "";
		ioctl (fd, EVIOCGNAME (sizeof Name), Name);
		m_nTouchFD = fd;
		m_bMultiTouch = bMT;
		m_nTouchMinX = X.minimum;
		m_nTouchMaxX = X.maximum;
		m_nTouchMinY = Y.minimum;
		m_nTouchMaxY = Y.maximum;
		LOGNOTE ("Touch %s (%s, %s): x %d..%d, y %d..%d", pPath, Name, bMT ? "multitouch" : "single",
			 X.minimum, X.maximum, Y.minimum, Y.maximum);

		return true;
	};

	if (strcmp (pTouch, "auto") != 0)
	{
		if (!Probe (pTouch))
		{
			LOGWARN ("%s: not a touch device", pTouch);

			return false;
		}

		return true;
	}

	std::vector<std::string> Devices;
	if (DIR *pDir = opendir ("/dev/input"))
	{
		while (dirent *pEntry = readdir (pDir))
		{
			if (strncmp (pEntry->d_name, "event", 5) == 0)
			{
				Devices.push_back (std::string ("/dev/input/") + pEntry->d_name);
			}
		}
		closedir (pDir);
	}
	std::sort (Devices.begin (), Devices.end (), [] (const std::string &a, const std::string &b)
		   { return atoi (a.c_str () + 16) < atoi (b.c_str () + 16); });
	for (const std::string &Device : Devices)
	{
		if (Probe (Device.c_str ()))
		{
			return true;
		}
	}
	LOGNOTE ("No touch device");

	return false;
}

// the canvas at the largest integer scale at which it fits on the panel as
// seen through the rotation (with the controls: and their minimal margins
// beside it); the buffer is the whole panel at that scale (the canvas centred
// in it, the controls in the margins, as wide as they get), so at most
// scale - 1 pixels of the panel stay unused at its edges
void CHostDRM::Layout (void)
{
	m_nLogicalWidth = m_nPanelWidth;
	m_nLogicalHeight = m_nPanelHeight;
	if (m_nRotate == 90 || m_nRotate == 270)
	{
		std::swap (m_nLogicalWidth, m_nLogicalHeight);
	}

	const int nMinWidth = CanvasWidth + (m_bControls ? 2 * CHostControls::MinMargin : 0);
	m_nScale = std::max (1, std::min (m_nLogicalWidth / nMinWidth, m_nLogicalHeight / CanvasHeight));
	m_nBufferWidth = std::max (nMinWidth, m_nLogicalWidth / m_nScale);
	m_nBufferHeight = std::max (CanvasHeight, m_nLogicalHeight / m_nScale);
	m_Buffer.assign ((size_t) m_nBufferWidth * m_nBufferHeight, 0);
	m_nOffsetX = (m_nBufferWidth - CanvasWidth) / 2;
	m_nOffsetY = (m_nBufferHeight - CanvasHeight) / 2;
	m_Controls.Layout (m_nBufferWidth, m_nBufferHeight, m_bControls ? m_nOffsetX : 0, CanvasWidth);

	m_nOriginX = std::max (0, (m_nLogicalWidth - m_nBufferWidth * m_nScale) / 2);
	m_nOriginY = std::max (0, (m_nLogicalHeight - m_nBufferHeight * m_nScale) / 2);
	m_bRedraw = true;

	LOGNOTE ("Panel %dx%d, rotation %u, buffer %dx%d at scale %d, origin %d,%d, controls %s",
		 m_nPanelWidth, m_nPanelHeight, m_nRotate, m_nBufferWidth, m_nBufferHeight, m_nScale,
		 m_nOriginX, m_nOriginY, m_bControls ? "on" : "off");
}

// buffer pixels -> scale x scale blocks on the logical panel -> the panel
// (rotated clockwise by m_nRotate): logical (lx, ly) is panel
//   0: (lx, ly)  90: (LH-1-ly, lx)  180: (LW-1-lx, LH-1-ly)  270: (ly, LW-1-lx)
void CHostDRM::Blit (int x, int y, int w, int h)
{
	if (w <= 0 || h <= 0)
	{
		return;
	}
	m_nUploadPixels += w * h;
	BeginFrame ();

	const int s = m_nScale, LW = m_nLogicalWidth, LH = m_nLogicalHeight;
	const unsigned nStride = m_nPitch / 4;
	for (int by = y; by < y + h; by++)
	{
		const uint16_t *pRow = m_Buffer.data () + (size_t) by * m_nBufferWidth;
		const int ly0 = m_nOriginY + by * s;
		for (int bx = x; bx < x + w; bx++)
		{
			const uint32_t c = ToXRGB (pRow[bx]);
			const int lx0 = m_nOriginX + bx * s;
			for (int j = 0; j < s; j++)
			{
				const int ly = ly0 + j;
				switch (m_nRotate)
				{
				case 0:
				{
					uint32_t *p = m_pPanel + (size_t) ly * nStride + lx0;
					for (int i = 0; i < s; i++) p[i] = c;
					break;
				}
				case 180:
				{
					uint32_t *p = m_pPanel + (size_t) (LH - 1 - ly) * nStride + (LW - lx0 - s);
					for (int i = 0; i < s; i++) p[i] = c;
					break;
				}
				case 90:	// column LH-1-ly, rows lx0 .. lx0+s-1
					for (int i = 0; i < s; i++)
						m_pPanel[(size_t) (lx0 + i) * nStride + (LH - 1 - ly)] = c;
					break;
				case 270:	// column ly, rows LW-1-lx
					for (int i = 0; i < s; i++)
						m_pPanel[(size_t) (LW - 1 - lx0 - i) * nStride + ly] = c;
					break;
				}
			}
		}
	}

	// the area on the panel, for drmModeDirtyFB
	int lx1 = m_nOriginX + x * s, ly1 = m_nOriginY + y * s;
	int lx2 = lx1 + w * s, ly2 = ly1 + h * s;		// exclusive
	TClip Clip;
	switch (m_nRotate)
	{
	case 0:   Clip = {(uint16_t) lx1, (uint16_t) ly1, (uint16_t) lx2, (uint16_t) ly2}; break;
	case 180: Clip = {(uint16_t) (LW - lx2), (uint16_t) (LH - ly2), (uint16_t) (LW - lx1), (uint16_t) (LH - ly1)}; break;
	case 90:  Clip = {(uint16_t) (LH - ly2), (uint16_t) lx1, (uint16_t) (LH - ly1), (uint16_t) lx2}; break;
	default:  Clip = {(uint16_t) ly1, (uint16_t) (LW - lx2), (uint16_t) ly2, (uint16_t) (LW - lx1)}; break;
	}
	m_Clips.push_back (Clip);
}

void CHostDRM::FlipHandler (int fd, unsigned nFrame, unsigned nSec, unsigned nUSec, void *pParam)
{
	(void) fd; (void) nFrame; (void) nSec; (void) nUSec;
	static_cast<CHostDRM *> (pParam)->m_bFlipPending = false;
}

// the last flip's event (at the vertical blank it took effect), at most
// nTimeoutMs; false: none came (then go on: at worst a torn frame)
bool CHostDRM::WaitFlip (int nTimeoutMs)
{
	drmEventContext Context = {};
	Context.version = 2;
	Context.page_flip_handler = FlipHandler;
	unsigned nStart = millis ();
	while (m_bFlipPending)
	{
		int nLeft = nTimeoutMs - (int) (millis () - nStart);
		pollfd Poll = {m_nFD, POLLIN, 0};
		if (nLeft <= 0 || poll (&Poll, 1, nLeft) <= 0)
		{
			m_bFlipPending = false;
			if (m_nFlipTimeouts++ == 0)
			{
				LOGWARN ("no page flip event within %d ms", nTimeoutMs);
			}

			return false;
		}
		drmHandleEvent (m_nFD, &Context);
	}

	return true;
}

void CHostDRM::BeginFrame (void)
{
	if (!m_bFlip || m_bFrameOpen)
	{
		return;
	}
	m_bFrameOpen = true;
	WaitFlip (100);
	// the back buffer is the frame before the front one: the front's last
	// changes into it, then this frame's on top
	const uint32_t *pFront = m_Buf[m_nBack ^ 1].pPixels;
	const size_t nStride = m_nPitch / 4;
	for (const TClip &Clip : m_PrevClips)
	{
		for (unsigned y = Clip.y1; y < Clip.y2; y++)
		{
			memcpy (m_pPanel + y * nStride + Clip.x1, pFront + y * nStride + Clip.x1,
				(Clip.x2 - Clip.x1) * sizeof (uint32_t));
		}
	}
	m_PrevClips.clear ();
}

void CHostDRM::Flush (void)
{
	if (m_bFlip && m_nFD >= 0 && m_bFrameOpen)
	{
		m_bFrameOpen = false;
		if (drmModePageFlip (m_nFD, m_nCRTC, m_Buf[m_nBack].nFB, DRM_MODE_PAGE_FLIP_EVENT, this) == 0)
		{
			m_bFlipPending = true;
			m_nFlips++;
			m_nFB = m_Buf[m_nBack].nFB;
			m_nBack ^= 1;
			m_pPanel = m_Buf[m_nBack].pPixels;
			m_PrevClips.swap (m_Clips);
			m_Clips.clear ();
			m_nPresents++;

			return;
		}
		// the driver doesn't flip: the drawn buffer becomes the scanout, one
		// buffer from now on
		LOGWARN ("page flip: %s, one buffer from now on", strerror (errno));
		m_bFlip = false;
		if (drmModeSetCrtc (m_nFD, m_nCRTC, m_Buf[m_nBack].nFB, 0, 0, &m_nConnector, 1, &m_Mode) == 0)
		{
			m_nFB = m_Buf[m_nBack].nFB;
		}
		else
		{
			m_nBack ^= 1;				// keep the one on the panel
			m_pPanel = m_Buf[m_nBack].pPixels;
			m_bRedraw = true;
		}
	}
	if (m_pFB)
	{
		for (const TClip &Clip : m_Clips)
		{
			CopyToFB (Clip);
		}
	}
	if (m_nFD >= 0 && !m_Clips.empty ())
	{
		// needed by displays that only refresh on request (DSI command mode,
		// SPI panels); video-mode displays scan out continuously and ignore it
		static_assert (sizeof (TClip) == sizeof (drmModeClip), "drm_clip_rect");
		drmModeDirtyFB (m_nFD, m_nFB, reinterpret_cast<drmModeClipPtr> (m_Clips.data ()), m_Clips.size ());
	}
	m_Clips.clear ();
	m_nPresents++;
}

// as CHostWindow::Render(): the canvas' dirty rectangle, the controls' margins
// when they change, at most m_nMinFrameMs apart while the canvas keeps changing
void CHostDRM::Render (bool bForce)
{
	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	unsigned nGeneration = pEmulator->GetGeneration ();
	bool bDisplayOn = pEmulator->IsDisplayOn ();
	bool bControlsDirty = m_bControls && m_Controls.IsDirty ();
	if (!m_bRedraw && nGeneration == m_nGeneration && bDisplayOn == m_bDisplayOn && !bControlsDirty)
	{
		return;
	}
	unsigned nNow = millis ();
	if (!bForce && !m_bRedraw && m_nMinFrameMs && nNow - m_nLastPresentMs < m_nMinFrameMs)
	{
		return;
	}

	bool bFull = m_bRedraw || bDisplayOn != m_bDisplayOn;
	m_bRedraw = false;
	m_bDisplayOn = bDisplayOn;

	int dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
	bool bCanvas = false;
	unsigned sx0, sy0, sx1, sy1;
	if (nGeneration != m_nGeneration)
	{
		m_nGeneration = nGeneration;
		if (pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1))
		{
			dx0 = std::max (0, pEmulator->NativeX (sx0));
			dy0 = std::max (0, pEmulator->NativeY (sy0));
			dx1 = std::min (CanvasWidth, pEmulator->NativeX (sx1 + 1));
			dy1 = std::min (CanvasHeight, pEmulator->NativeY (sy1 + 1));
			bCanvas = dx1 > dx0 && dy1 > dy0;
		}
		else
		{
			bFull = true;
		}
	}
	else if (bFull)
	{
		pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1);
	}

	uint16_t *pPixels = m_Buffer.data ();
	if (bFull)
	{
		std::fill (m_Buffer.begin (), m_Buffer.end (), 0);
		if (bDisplayOn)
		{
			for (int y = 0; y < CanvasHeight; y++)
			{
				memcpy (pPixels + (size_t) (y + m_nOffsetY) * m_nBufferWidth + m_nOffsetX,
					pEmulator->GetNativeRow (y), CanvasWidth * sizeof (uint16_t));
			}
		}
		if (m_bControls)
		{
			m_Controls.Draw (pPixels, m_nBufferWidth, m_nBufferHeight);
		}
		Blit (0, 0, m_nBufferWidth, m_nBufferHeight);
	}
	else
	{
		if (bCanvas && bDisplayOn)
		{
			for (int y = dy0; y < dy1; y++)
			{
				memcpy (pPixels + (size_t) (y + m_nOffsetY) * m_nBufferWidth + m_nOffsetX + dx0,
					pEmulator->GetNativeRow (y) + dx0, (dx1 - dx0) * sizeof (uint16_t));
			}
			Blit (dx0 + m_nOffsetX, dy0 + m_nOffsetY, dx1 - dx0, dy1 - dy0);
		}
		if (bControlsDirty)
		{
			m_Controls.Draw (pPixels, m_nBufferWidth, m_nBufferHeight);
			int nRight = m_nOffsetX + CanvasWidth;
			Blit (0, 0, m_nOffsetX, m_nBufferHeight);
			Blit (nRight, 0, m_nBufferWidth - nRight, m_nBufferHeight);
		}
	}

	Flush ();
	m_nLastPresentMs = nNow;
}

bool CHostDRM::PanelToBuffer (int px, int py, int *pX, int *pY) const
{
	const int LW = m_nLogicalWidth, LH = m_nLogicalHeight;
	int lx, ly;
	switch (m_nRotate)
	{
	case 0:   lx = px;          ly = py;          break;
	case 90:  lx = py;          ly = LH - 1 - px; break;
	case 180: lx = LW - 1 - px; ly = LH - 1 - py; break;
	default:  lx = LW - 1 - py; ly = px;          break;
	}
	int bx = (lx - m_nOriginX) / m_nScale, by = (ly - m_nOriginY) / m_nScale;
	*pX = std::min (std::max (bx, 0), m_nBufferWidth - 1);
	*pY = std::min (std::max (by, 0), m_nBufferHeight - 1);

	return lx >= m_nOriginX && ly >= m_nOriginY && bx < m_nBufferWidth && by < m_nBufferHeight;
}

// as CHostWindow::HandlePointer(): the controls, else the canvas (up to 4 fingers: host_touch_finger())
void CHostDRM::HandlePointer (int nPointer, TAction Action, int x, int y)
{
	switch (Action)
	{
	case ActionDown:
		if (!m_bControls || !m_Controls.Down (nPointer, x, y))
		{
			host_touch_finger (nPointer, HostTouchDown, x - m_nOffsetX, y - m_nOffsetY);
		}
		break;

	case ActionMove:
		if (!host_touch_finger (nPointer, HostTouchMove, x - m_nOffsetX, y - m_nOffsetY) && m_bControls)
		{
			m_Controls.Move (nPointer, x, y);
		}
		break;

	case ActionUp:
		if (!host_touch_finger (nPointer, HostTouchUp, 0, 0) && m_bControls)
		{
			m_Controls.Up (nPointer);
		}
		break;
	}
}

// evdev: multitouch protocol B (slots, tracking ids) or single touch, to
// panel pixels (the axes' ranges), to buffer pixels
void CHostDRM::ReadTouch (void)
{
	input_event Events[64];
	ssize_t n;
	while ((n = read (m_nTouchFD, Events, sizeof Events)) > 0)
	{
		for (size_t i = 0; i < n / sizeof Events[0]; i++)
		{
			const input_event &e = Events[i];
			TSlot &s = m_Slot[m_nSlot];
			if (e.type == EV_ABS)
			{
				switch (e.code)
				{
				case ABS_MT_SLOT:
					m_nSlot = std::min (std::max (e.value, 0), MaxSlots - 1);
					break;
				case ABS_MT_TRACKING_ID:
					s.nID = e.value;
					s.bChanged = true;
					break;
				case ABS_MT_POSITION_X:
					s.x = e.value; s.bChanged = true;
					break;
				case ABS_MT_POSITION_Y:
					s.y = e.value; s.bChanged = true;
					break;
				case ABS_X:
					if (!m_bMultiTouch) { m_Slot[0].x = e.value; m_Slot[0].bChanged = true; }
					break;
				case ABS_Y:
					if (!m_bMultiTouch) { m_Slot[0].y = e.value; m_Slot[0].bChanged = true; }
					break;
				}
			}
			else if (e.type == EV_KEY && e.code == BTN_TOUCH && !m_bMultiTouch)
			{
				m_Slot[0].nID = e.value ? 0 : -1;
				m_Slot[0].bChanged = true;
			}
			else if (e.type == EV_SYN && e.code == SYN_REPORT)
			{
				for (int k = 0; k < MaxSlots; k++)
				{
					TSlot &t = m_Slot[k];
					if (!t.bChanged)
					{
						continue;
					}
					t.bChanged = false;
					// the device's axes, normalized (0..65535), swapped, flipped
					int nx = (int) ((long long) (std::min (std::max (t.x, m_nTouchMinX), m_nTouchMaxX) - m_nTouchMinX)
							* 65535 / std::max (1, m_nTouchMaxX - m_nTouchMinX));
					int ny = (int) ((long long) (std::min (std::max (t.y, m_nTouchMinY), m_nTouchMaxY) - m_nTouchMinY)
							* 65535 / std::max (1, m_nTouchMaxY - m_nTouchMinY));
					if (m_bTouchSwapXY)
					{
						std::swap (nx, ny);
					}
					if (m_bTouchFlipX)
					{
						nx = 65535 - nx;
					}
					if (m_bTouchFlipY)
					{
						ny = 65535 - ny;
					}
					int px = std::min ((int) ((long long) nx * m_nPanelWidth / 65536), m_nPanelWidth - 1);
					int py = std::min ((int) ((long long) ny * m_nPanelHeight / 65536), m_nPanelHeight - 1);
					int bx, by;
					PanelToBuffer (px, py, &bx, &by);
					if (t.nID >= 0 && !t.bDown)
					{
						t.bDown = true;
						HandlePointer (k, ActionDown, bx, by);
					}
					else if (t.nID >= 0)
					{
						HandlePointer (k, ActionMove, bx, by);
					}
					else if (t.bDown)
					{
						t.bDown = false;
						HandlePointer (k, ActionUp, bx, by);
					}
				}
				host_app_wake ();
			}
		}
	}
}

void CHostDRM::Run (void)
{
	while (true)
	{
		pollfd Poll = {m_nTouchFD, POLLIN, 0};
		if (poll (&Poll, m_nTouchFD >= 0 ? 1 : 0, 15) > 0 && (Poll.revents & POLLIN))
		{
			ReadTouch ();
		}

		if (m_pPollHandler)
		{
			(*m_pPollHandler) (m_pPollParam);
		}
		if (m_bControls)
		{
			m_Controls.Tick ();
		}
		Render (false);
	}
}

bool CHostDRM::HandleCommand (const char *pCommand, std::string *pReply)
{
	char Text[256];
	if (strcmp (pCommand, "window") == 0)
	{
		snprintf (Text, sizeof Text, "panel %dx%d%s rotate %u buffer %dx%d scale %d origin %d,%d canvas %d,%d "
			  "controls %s presents %u uploads %u flip %s flips %u flip_timeouts %u", m_nPanelWidth,
			  m_nPanelHeight, m_pFB ? " (fb)" : m_nFD < 0 ? " (sim)" : "",
			  m_nRotate, m_nBufferWidth, m_nBufferHeight, m_nScale, m_nOriginX, m_nOriginY,
			  m_nOffsetX, m_nOffsetY, m_bControls ? "on" : "off", m_nPresents, m_nUploadPixels,
			  m_bFlip ? "on" : "off", m_nFlips, m_nFlipTimeouts);
		*pReply = Text;

		return true;
	}
	if (strncmp (pCommand, "winshot ", 8) == 0)
	{
		Render (true);
		*pReply = host_png_write_rgb565 (pCommand + 8, m_Buffer.data (), m_nBufferWidth, m_nBufferWidth,
						 m_nBufferHeight) ? "ok" : "error";

		return true;
	}
	if (strncmp (pCommand, "screen ", 7) == 0)
	{
		Render (true);
		if (m_bFlip)
		{
			WaitFlip (100);
		}
		const uint32_t *Shown = m_bFlip ? m_Buf[m_nBack ^ 1].pPixels : m_pPanel;
		std::vector<uint16_t> Pixels ((size_t) m_nPanelWidth * m_nPanelHeight);
		for (int y = 0; y < m_nPanelHeight; y++)
		{
			const uint32_t *pRow = Shown + (size_t) y * (m_nPitch / 4);
			for (int x = 0; x < m_nPanelWidth; x++)
			{
				uint32_t c = pRow[x];
				Pixels[(size_t) y * m_nPanelWidth + x] =
					(c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F);
			}
		}
		*pReply = host_png_write_rgb565 (pCommand + 7, Pixels.data (), m_nPanelWidth, m_nPanelWidth,
						 m_nPanelHeight) ? "ok" : "error";

		return true;
	}
	char Action[8];
	int nPointer, x, y;
	bool bPanel = sscanf (pCommand, "touch %7s %d %d %d", Action, &nPointer, &x, &y) == 4;
	if (bPanel || sscanf (pCommand, "pointer %7s %d %d %d", Action, &nPointer, &x, &y) == 4)
	{
		if (bPanel)
		{
			PanelToBuffer (x, y, &x, &y);
		}
		TAction a = strcmp (Action, "down") == 0 ? ActionDown : strcmp (Action, "up") == 0 ? ActionUp : ActionMove;
		HandlePointer (nPointer, a, x, y);
		host_app_wake ();
		snprintf (Text, sizeof Text, "ok %d,%d", x, y);
		*pReply = Text;

		return true;
	}

	return false;
}
