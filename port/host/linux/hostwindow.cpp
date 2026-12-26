//
// hostwindow.cpp
//
#include "hostwindow.h"
#include "hostboard.h"
#include "hostdisplay.h"
#include "ili9341emu.h"
#include "hostcontrols.h"
#include "hostapp.h"
#include "zynmcp.h"
#include <Arduino.h>
#include <circle/logger.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include <utility>

LOGMODULE ("window");

static const int CanvasWidth = CILI9341Emulator::NativeWidth;
static const unsigned DefaultMaxFPS = 30;	// SetMaxFPS(), --max-fps
static const int CanvasHeight = CILI9341Emulator::NativeHeight;

// with the controls: the margins of the window's initial size (buffer pixels)
static const int InitialMargin = 80;

// pointer numbers (CHostControls): the mouse, the replay, fingers from FingerBase
static const int MousePointer = 0;
static const int ReplayPointer = 1;
static const int FingerBase = 2;

const char CHostWindow::Help[] =
	"  mouse                touch\n"
	"  wheel, Up/Down       right encoder (navigate)\n"
	"  Left/Right           right encoder\n"
	"  Return, Space        right encoder push (hold for a long push)\n"
	"  PageUp/PageDown      left encoder (volume)\n"
	"  Escape, Backspace    left encoder push (back)\n"
	"  F1..F4               S1..S4: main menu, voice select, pattern editor, song\n"
	"  F12                  screenshot (mdt-N.png, also on SIGUSR1)\n"
	"  Shift+F12            the window with the controls, unrotated (mdt-window-N.png, also on SIGUSR2)\n"
	"on-screen controls (--controls; mouse or fingers, in the margins beside the canvas):\n"
	"  left: L encoder, S1, S2; right: R encoder, S3, S4\n"
	"  encoder strip: drag = turn (L: up = clockwise, R: down = clockwise), tap = push,\n"
	"                 held still 500 ms = long push\n";

static volatile sig_atomic_t s_bScreenshotRequest = 0;
static volatile sig_atomic_t s_bWindowShotRequest = 0;

static void ScreenshotSignal (int nSignal)
{
	if (nSignal == SIGUSR2)
	{
		s_bWindowShotRequest = 1;
	}
	else
	{
		s_bScreenshotRequest = 1;
	}
}

void CHostWindow::SetPollHandler (void (*pHandler) (void *pParam), void *pParam)
{
	m_pPollParam = pParam;
	m_pPollHandler = pHandler;
}

CHostWindow::CHostWindow (CMDTInput *pInput)
:	m_pInput (pInput),
	m_nScale (2),
	m_nRotate (0),
	m_bScreenOK (false),
	m_pWindow (nullptr),
	m_pRenderer (nullptr),
	m_pTexture (nullptr),
	m_nGeneration (~0U),
	m_nScreenshots (0),
	m_bControls (false),
	m_bAutoControls (false),
	m_nWindowWidth (0),
	m_nWindowHeight (0),
	m_nBufferWidth (CanvasWidth),
	m_nBufferHeight (CanvasHeight),
	m_nOffsetX (0),
	m_nOffsetY (0),
	m_bDisplayOn (true),
	m_bRedraw (true),
	m_nPresents (0),
	m_nMinFrameMs (1000 / DefaultMaxFPS),
	m_nLastPresentMs (0),
	m_nUploadPixels (0),
	m_nReplayPos (0),
	m_nReplayNext (0),
	m_pPollHandler (nullptr),
	m_pPollParam (nullptr),
	m_ReplayKeyDown (SDLK_UNKNOWN),
	m_bReplayHeld (false)
{
}

bool CHostWindow::Initialize (unsigned nScale, int nControls, unsigned nRotate, int nCursor)
{
	m_nScale = nScale;
	m_nRotate = nRotate;

	signal (SIGUSR1, ScreenshotSignal);
	signal (SIGUSR2, ScreenshotSignal);

	if (SDL_Init (SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	m_bControls = nControls > 0 || (nControls < 0 && SDL_GetNumTouchDevices () > 0);
	m_bAutoControls = nControls < 0;		// also on with the first finger
	LOGNOTE ("On-screen controls %s (%d touch devices)", m_bControls ? "on" : "off", SDL_GetNumTouchDevices ());

	// the mouse cursor: off with a touch screen or on kmsdrm (a phone or a
	// panel without a compositor, where SDL draws one itself)
	const char *pVideoDriver = SDL_GetCurrentVideoDriver ();
	bool bKMSDRM = pVideoDriver != nullptr && strcmp (pVideoDriver, "kmsdrm") == 0;
	bool bCursor = nCursor > 0 || (nCursor < 0 && SDL_GetNumTouchDevices () == 0 && !bKMSDRM);
	if (!bCursor)
	{
		SDL_ShowCursor (SDL_DISABLE);
	}
	LOGNOTE ("Mouse cursor %s (video driver %s)", bCursor ? "on" : "off", pVideoDriver ? pVideoDriver : "?");

	// with the controls a wider window: the canvas at the scale and the margins
	// (rotated by 90 or 270 degrees: portrait)
	int nWidth = (CanvasWidth + (m_bControls ? 2 * InitialMargin : 0)) * nScale;
	int nHeight = CanvasHeight * nScale;
	if (m_nRotate == 90 || m_nRotate == 270)
	{
		std::swap (nWidth, nHeight);
	}
	m_pWindow = SDL_CreateWindow ("MicroDexed-touch", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
				      nWidth, nHeight, SDL_WINDOW_RESIZABLE);
	if (!m_pWindow)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	m_pRenderer = SDL_CreateRenderer (m_pWindow, -1, SDL_RENDERER_PRESENTVSYNC);
	if (!m_pRenderer)
	{
		m_pRenderer = SDL_CreateRenderer (m_pWindow, -1, SDL_RENDERER_SOFTWARE);
	}
	if (!m_pRenderer)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	// the texture's format: RGB565 if the renderer takes it as it is, else a
	// 32-bit format it does, converted here (Upload()). SDL3's GLES2 renderer
	// (also through sdl2-compat) backs an RGB565 texture by a 32-bit one and
	// uploads all of it on every update, whatever rectangle changed (S5 mini:
	// ~750 KB per update in Mesa's util_copy_box)
	m_TextureFormat = SDL_PIXELFORMAT_RGB565;
	SDL_RendererInfo Info;
	if (SDL_GetRendererInfo (m_pRenderer, &Info) == 0)
	{
		static const Uint32 Preferred[] = {SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_ABGR8888,
						   SDL_PIXELFORMAT_ARGB8888, SDL_PIXELFORMAT_XBGR8888,
						   SDL_PIXELFORMAT_XRGB8888};
		bool bFound = false;
		for (Uint32 Format : Preferred)
		{
			for (Uint32 i = 0; !bFound && i < Info.num_texture_formats; i++)
			{
				if (Info.texture_formats[i] == Format)
				{
					m_TextureFormat = Format;
					bFound = true;
				}
			}
		}
		LOGNOTE ("Renderer %s, texture %s", Info.name, SDL_GetPixelFormatName (m_TextureFormat));
	}

	// keep the aspect ratio and sharp pixels when resized
	SetLogicalSize ();
	SDL_SetHint (SDL_HINT_RENDER_SCALE_QUALITY, "nearest");

	m_pTexture = SDL_CreateTexture (m_pRenderer, m_TextureFormat, SDL_TEXTUREACCESS_STREAMING,
					CILI9341Emulator::NativeWidth, CILI9341Emulator::NativeHeight);
	if (!m_pTexture)
	{
		LOGERR ("SDL: %s", SDL_GetError ());

		return false;
	}

	if (m_bControls)
	{
		Layout ();
	}
	if (m_nRotate)
	{
		LOGNOTE ("Rotated by %u degrees", m_nRotate);
	}

	return true;
}

void CHostWindow::SetLogicalSize (void)
{
	int nWidth = m_bControls ? m_nBufferWidth : CanvasWidth;
	int nHeight = m_bControls ? m_nBufferHeight : CanvasHeight;
	if (m_nRotate == 90 || m_nRotate == 270)
	{
		std::swap (nWidth, nHeight);
	}
	SDL_RenderSetLogicalSize (m_pRenderer, nWidth, nHeight);
}

void CHostWindow::ToBuffer (int *pX, int *pY) const
{
	// the inverse of Present()'s rotation (pixel indices)
	int nWidth = m_bControls ? m_nBufferWidth : CanvasWidth;
	int nHeight = m_bControls ? m_nBufferHeight : CanvasHeight;
	int x = *pX, y = *pY;
	switch (m_nRotate)
	{
	case 90:	*pX = y;		*pY = nHeight - 1 - x;	break;
	case 180:	*pX = nWidth - 1 - x;	*pY = nHeight - 1 - y;	break;
	case 270:	*pX = nWidth - 1 - y;	*pY = x;		break;
	default:						break;
	}
}

void CHostWindow::Present (void)
{
	SDL_RenderClear (m_pRenderer);

	if (m_nRotate == 0)
	{
		SDL_RenderCopy (m_pRenderer, m_pTexture, nullptr, nullptr);
	}
	else
	{
		// the texture's rectangle, centred in the rotated logical area, turned
		// about its centre: buffer (0, 0) is top right at 90 degrees
		int nWidth = m_bControls ? m_nBufferWidth : CanvasWidth;
		int nHeight = m_bControls ? m_nBufferHeight : CanvasHeight;
		SDL_Rect Dest = {0, 0, nWidth, nHeight};
		if (m_nRotate != 180)
		{
			Dest.x = (nHeight - nWidth) / 2;
			Dest.y = (nWidth - nHeight) / 2;
		}
		SDL_RenderCopyEx (m_pRenderer, m_pTexture, nullptr, &Dest, m_nRotate, nullptr, SDL_FLIP_NONE);
	}

	if (!m_ScreenFile.empty ())
	{
		m_bScreenOK = ReadScreen (m_ScreenFile.c_str ());
		m_ScreenFile.clear ();
	}

	SDL_RenderPresent (m_pRenderer);
	m_nPresents++;
}

bool CHostWindow::ReadScreen (const char *pFileName)
{
	int nWidth, nHeight;
	if (SDL_GetRendererOutputSize (m_pRenderer, &nWidth, &nHeight) != 0)
	{
		LOGWARN ("SDL: %s", SDL_GetError ());

		return false;
	}

	std::vector<uint16_t> Pixels (nWidth * nHeight);
	if (SDL_RenderReadPixels (m_pRenderer, nullptr, SDL_PIXELFORMAT_RGB565, Pixels.data (),
				  nWidth * sizeof (uint16_t)) != 0)
	{
		LOGWARN ("SDL: %s", SDL_GetError ());

		return false;
	}

	return host_png_write_rgb565 (pFileName, Pixels.data (), nWidth, nWidth, nHeight);
}

void CHostWindow::Layout (void)
{
	SDL_GetWindowSize (m_pWindow, &m_nWindowWidth, &m_nWindowHeight);

	// the buffer for the window as it is seen (rotated)
	int nWidth = m_nWindowWidth, nHeight = m_nWindowHeight;
	if (m_nRotate == 90 || m_nRotate == 270)
	{
		std::swap (nWidth, nHeight);
	}
	int nBufferWidth, nBufferHeight;
	CHostControls::GetBufferSize (nWidth, nHeight, CanvasWidth, CanvasHeight,
				      &nBufferWidth, &nBufferHeight);
	if (nBufferWidth != m_nBufferWidth || nBufferHeight != m_nBufferHeight || m_Buffer.empty ())
	{
		SDL_Texture *pTexture = SDL_CreateTexture (m_pRenderer, m_TextureFormat,
							   SDL_TEXTUREACCESS_STREAMING, nBufferWidth, nBufferHeight);
		if (!pTexture)
		{
			LOGERR ("SDL: %s", SDL_GetError ());

			return;
		}
		SDL_DestroyTexture (m_pTexture);
		m_pTexture = pTexture;

		m_nBufferWidth = nBufferWidth;
		m_nBufferHeight = nBufferHeight;
		m_Buffer.assign (nBufferWidth * nBufferHeight, 0);
	}

	m_nOffsetX = (m_nBufferWidth - CanvasWidth) / 2;
	m_nOffsetY = (m_nBufferHeight - CanvasHeight) / 2;
	m_Controls.Layout (m_nBufferWidth, m_nBufferHeight, m_nOffsetX, CanvasWidth);
	SetLogicalSize ();
	m_bRedraw = true;

	LOGNOTE ("Window %dx%d, buffer %dx%d", m_nWindowWidth, m_nWindowHeight, m_nBufferWidth, m_nBufferHeight);
}

void CHostWindow::SetReplay (const char *pKeys, unsigned nDelayMs)
{
	m_Replay = pKeys;
	m_nReplayPos = 0;
	m_nReplayNext = SDL_GetTicks () + nDelayMs;
}

void CHostWindow::Run (void)
{
	while (true)
	{
		SDL_Event Event;
		if (SDL_WaitEventTimeout (&Event, 15))
		{
			host_app_wake ();	// input for the sketch, probably

			do
			{
				int x, y;
				switch (Event.type)
				{
				case SDL_QUIT:
					return;

				case SDL_KEYDOWN:
				case SDL_KEYUP:
					HandleKey (Event.key.keysym.sym, Event.type == SDL_KEYDOWN, Event.key.repeat != 0);
					break;

				case SDL_MOUSEBUTTONDOWN:
				case SDL_MOUSEBUTTONUP:
					if (Event.button.button != SDL_BUTTON_LEFT)
					{
						break;
					}
					x = Event.button.x;
					y = Event.button.y;
					ToBuffer (&x, &y);	// logical renderer coordinates, rotated
					if (!m_bControls)
					{
						HandleMouse (x, y, Event.type == SDL_MOUSEBUTTONDOWN);
					}
					else if (Event.button.which != SDL_TOUCH_MOUSEID)	// fingers: below
					{
						HandlePointer (MousePointer,
							       Event.type == SDL_MOUSEBUTTONDOWN ? PointerDown : PointerUp,
							       x, y);
					}
					break;

				case SDL_MOUSEMOTION:
					if (!(Event.motion.state & SDL_BUTTON_LMASK))
					{
						break;
					}
					x = Event.motion.x;
					y = Event.motion.y;
					ToBuffer (&x, &y);
					if (!m_bControls)
					{
						HandleMouse (x, y, true);
					}
					else if (Event.motion.which != SDL_TOUCH_MOUSEID)
					{
						HandlePointer (MousePointer, PointerMove, x, y);
					}
					break;

				case SDL_FINGERDOWN:
				case SDL_FINGERMOTION:
				case SDL_FINGERUP:
					// without the controls the touch-synthesized mouse
					// events are the touch, as before
					if (   !m_bControls && m_bAutoControls
					    && Event.type == SDL_FINGERDOWN)
					{
						EnableControls ();	// not known at the start
					}
					if (m_bControls)
					{
						HandleFinger (Event.tfinger,   Event.type == SDL_FINGERDOWN ? PointerDown
									     : Event.type == SDL_FINGERUP ? PointerUp
									     : PointerMove);
					}
					break;

				case SDL_WINDOWEVENT:
					if (m_bControls && Event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
					{
						Layout ();
					}
					m_bRedraw = true;	// exposed, resized, shown, ...
					break;

				case SDL_MOUSEWHEEL:
					if (Event.wheel.y)
					{
						char Command[20];
						// as Up / Down
						snprintf (Command, sizeof Command, "enc r %d",
							  host_up_is_more () ? Event.wheel.y : -Event.wheel.y);
						m_pInput->Inject (Command);
					}
					break;
				}
			}
			while (SDL_PollEvent (&Event));
		}

		Replay ();

		if (m_pPollHandler)
		{
			(*m_pPollHandler) (m_pPollParam);
		}

		if (s_bScreenshotRequest)
		{
			s_bScreenshotRequest = 0;
			Screenshot (false);
		}

		if (m_bControls)
		{
			m_Controls.Tick ();		// long pushes
		}

		Render (s_bWindowShotRequest);

		if (s_bWindowShotRequest)		// after Render(): the buffer is current
		{
			s_bWindowShotRequest = 0;
			Screenshot (true);
		}
	}
}

void CHostWindow::Screenshot (bool bWindow)
{
	char FileName[32];
	snprintf (FileName, sizeof FileName, bWindow ? "mdt-window-%u.png" : "mdt-%u.png", ++m_nScreenshots);
	if (bWindow ? WindowShot (FileName) : host_screenshot_png (FileName))
	{
		LOGNOTE ("Screenshot %s", FileName);
	}
}

void CHostWindow::EnableControls (void)
{
	LOGNOTE ("A touch screen: on-screen controls on");

	host_touch_set (false, 0, 0);		// a touch-synthesized mouse press
	host_touch_clear ();
	m_bControls = true;
	Layout ();
}

void CHostWindow::Render (bool bForce)
{
	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();

	// only when something changed (or the window needs it): an idle MDT
	// costs no uploads and presents
	unsigned nGeneration = pEmulator->GetGeneration ();
	bool bDisplayOn = pEmulator->IsDisplayOn ();
	bool bControlsDirty = m_bControls && m_Controls.IsDirty ();
	if (!m_bRedraw && nGeneration == m_nGeneration && bDisplayOn == m_bDisplayOn && !bControlsDirty)
	{
		return;
	}

	// the frame rate cap: the changes stay pending (the emulator's dirty
	// rectangle grows) until the next frame
	Uint32 nNow = SDL_GetTicks ();
	if (!bForce && !m_bRedraw && m_nMinFrameMs && nNow - m_nLastPresentMs < m_nMinFrameMs)
	{
		return;
	}

	bool bFull = m_bRedraw || bDisplayOn != m_bDisplayOn;
	m_bRedraw = false;
	m_bDisplayOn = bDisplayOn;

	// the canvas' changed rectangle (native pixels), as the Circle port's
	// display update (app/mdt/mdtdisplay.cpp); the GLES2 renderers convert
	// the RGB565 texture on each upload: only what changed (S5 mini: the
	// whole canvas ~47 times a second cost 60 % of the main thread)
	SDL_Rect Dirty = {0, 0, CanvasWidth, CanvasHeight};
	bool bCanvas = false;
	unsigned sx0, sy0, sx1, sy1;
	if (nGeneration != m_nGeneration)
	{
		m_nGeneration = nGeneration;
		if (pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1))
		{
			int dx0 = pEmulator->NativeX (sx0);
			int dy0 = pEmulator->NativeY (sy0);
			int dx1 = pEmulator->NativeX (sx1 + 1);		// exclusive
			int dy1 = pEmulator->NativeY (sy1 + 1);
			if (dx0 < 0) dx0 = 0;
			if (dy0 < 0) dy0 = 0;
			if (dx1 > CanvasWidth) dx1 = CanvasWidth;
			if (dy1 > CanvasHeight) dy1 = CanvasHeight;
			if (dx1 > dx0 && dy1 > dy0)
			{
				Dirty = {dx0, dy0, dx1 - dx0, dy1 - dy0};
				bCanvas = true;
			}
		}
		else
		{
			bFull = true;		// a change without a rectangle (e.g. inverted)
		}
	}
	else if (bFull)
	{
		pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1);	// all of it is uploaded
	}

	if (!m_bControls)
	{
		if (bFull)
		{
			Upload (nullptr, pEmulator->GetNativeRow (0), CanvasWidth, CanvasWidth, CanvasHeight);
		}
		else if (bCanvas)
		{
			Upload (&Dirty, pEmulator->GetNativeRow (Dirty.y) + Dirty.x, CanvasWidth, Dirty.w, Dirty.h);
		}

		if (bDisplayOn)
		{
			Present ();
		}
		else
		{
			SDL_RenderClear (m_pRenderer);
			SDL_RenderPresent (m_pRenderer);
			m_nPresents++;
		}
		m_nLastPresentMs = nNow;

		return;
	}

	// the canvas and the controls in the buffer, as on Android (androidwindow.cpp)
	uint16_t *pPixels = m_Buffer.data ();
	if (bFull)
	{
		for (int y = 0; y < m_nBufferHeight; y++)
		{
			uint16_t *pRow = pPixels + y * m_nBufferWidth + m_nOffsetX;
			int nCanvasY = y - m_nOffsetY;
			if (!bDisplayOn || nCanvasY < 0 || nCanvasY >= CanvasHeight)
			{
				memset (pRow, 0, CanvasWidth * sizeof (uint16_t));
			}
			else
			{
				memcpy (pRow, pEmulator->GetNativeRow (nCanvasY), CanvasWidth * sizeof (uint16_t));
			}
		}
		m_Controls.Draw (pPixels, m_nBufferWidth, m_nBufferHeight);

		Upload (nullptr, pPixels, m_nBufferWidth, m_nBufferWidth, m_nBufferHeight);
	}
	else
	{
		if (bCanvas && bDisplayOn)
		{
			for (int y = Dirty.y; y < Dirty.y + Dirty.h; y++)
			{
				memcpy (pPixels + (y + m_nOffsetY) * m_nBufferWidth + m_nOffsetX + Dirty.x,
					pEmulator->GetNativeRow (y) + Dirty.x, Dirty.w * sizeof (uint16_t));
			}
			SDL_Rect Rect = {Dirty.x + m_nOffsetX, Dirty.y + m_nOffsetY, Dirty.w, Dirty.h};
			Upload (&Rect, pPixels + Rect.y * m_nBufferWidth + Rect.x, m_nBufferWidth, Rect.w, Rect.h);
		}
		if (bControlsDirty)
		{
			// the controls draw the margins beside the canvas only
			m_Controls.Draw (pPixels, m_nBufferWidth, m_nBufferHeight);
			int nRightX = m_nOffsetX + CanvasWidth;
			SDL_Rect Margin[2] = {{0, 0, m_nOffsetX, m_nBufferHeight},
					      {nRightX, 0, m_nBufferWidth - nRightX, m_nBufferHeight}};
			for (const SDL_Rect &Rect : Margin)
			{
				if (Rect.w > 0)
				{
					Upload (&Rect, pPixels + Rect.x, m_nBufferWidth, Rect.w, Rect.h);
				}
			}
		}
	}

	Present ();
	m_nLastPresentMs = nNow;
}

void CHostWindow::Upload (const SDL_Rect *pRect, const uint16_t *pPixels, int nPitch, int w, int h)
{
	m_nUploadPixels += w * h;
	if (m_TextureFormat == SDL_PIXELFORMAT_RGB565)
	{
		SDL_UpdateTexture (m_pTexture, pRect, pPixels, nPitch * sizeof (uint16_t));

		return;
	}

	// SDL's packed formats name the bits of a 32-bit value: ABGR8888 is
	// A << 24 | B << 16 | G << 8 | R (bytes R, G, B, A in memory)
	const bool bBGR =    m_TextureFormat == SDL_PIXELFORMAT_ABGR8888
			  || m_TextureFormat == SDL_PIXELFORMAT_XBGR8888;
	m_Convert.resize ((size_t) w * h);
	uint32_t *pOut = m_Convert.data ();
	for (int y = 0; y < h; y++)
	{
		const uint16_t *pIn = pPixels + y * nPitch;
		for (int x = 0; x < w; x++)
		{
			uint16_t v = pIn[x];
			uint32_t r = (v >> 11) & 0x1F, g = (v >> 5) & 0x3F, b = v & 0x1F;
			r = r << 3 | r >> 2;
			g = g << 2 | g >> 4;
			b = b << 3 | b >> 2;
			*pOut++ = 0xFF000000U | (bBGR ? b << 16 | g << 8 | r : r << 16 | g << 8 | b);
		}
	}
	SDL_UpdateTexture (m_pTexture, pRect, m_Convert.data (), w * sizeof (uint32_t));
}

bool CHostWindow::WindowShot (const char *pFileName)
{
	if (!m_bControls)
	{
		return host_screenshot_png (pFileName);		// the window is the canvas
	}

	return host_png_write_rgb565 (pFileName, m_Buffer.data (), m_nBufferWidth, m_nBufferWidth, m_nBufferHeight);
}

void CHostWindow::HandlePointer (int nPointer, TPointerAction Action, int x, int y)
{
	switch (Action)
	{
	case PointerDown:
		// not on a control: a finger on the canvas (the first one is MDT's
		// touch, the others the virtual keyboard's further fingers)
		if (!m_Controls.Down (nPointer, x, y))
		{
			host_touch_finger (nPointer, HostTouchDown, x - m_nOffsetX, y - m_nOffsetY);
		}
		break;

	case PointerMove:
		if (!host_touch_finger (nPointer, HostTouchMove, x - m_nOffsetX, y - m_nOffsetY))
		{
			m_Controls.Move (nPointer, x, y);
		}
		break;

	case PointerUp:
		if (!host_touch_finger (nPointer, HostTouchUp, 0, 0))
		{
			m_Controls.Up (nPointer);
		}
		break;
	}
}

void CHostWindow::HandleFinger (const SDL_TouchFingerEvent &Event, TPointerAction Action)
{
	// normalized window coordinates -> the renderer's logical ones: buffer pixels
	int nWidth, nHeight;
	SDL_GetWindowSize (m_pWindow, &nWidth, &nHeight);
	float x, y;
	SDL_RenderWindowToLogical (m_pRenderer, (int) (Event.x * nWidth), (int) (Event.y * nHeight), &x, &y);
	int nX = (int) SDL_floorf (x), nY = (int) SDL_floorf (y);
	ToBuffer (&nX, &nY);

	HandlePointer (FingerBase + (int) (Event.fingerId & 0x3FFFFFFF), Action, nX, nY);
}

bool CHostWindow::HandleCommand (const char *pCommand, std::string *pReply)
{
	char Text[320];

	int nWidth, nHeight;
	if (sscanf (pCommand, "window %dx%d", &nWidth, &nHeight) == 2)
	{
		SDL_SetWindowSize (m_pWindow, nWidth, nHeight);	// SDL_WINDOWEVENT_SIZE_CHANGED: Layout()
		*pReply = "ok";

		return true;
	}

	if (strcmp (pCommand, "window") == 0)
	{
		char Controls[192];
		m_Controls.Describe (Controls, sizeof Controls);
		SDL_GetWindowSize (m_pWindow, &m_nWindowWidth, &m_nWindowHeight);
		snprintf (Text, sizeof Text, "window %dx%d buffer %dx%d canvas %d,%d controls %s presents %u uploads %u",
			  m_nWindowWidth, m_nWindowHeight, m_nBufferWidth, m_nBufferHeight,
			  m_nOffsetX, m_nOffsetY, m_bControls ? Controls : "off", m_nPresents, m_nUploadPixels);
		if (m_nRotate)
		{
			size_t nLength = strlen (Text);
			snprintf (Text + nLength, sizeof Text - nLength, " rotate %u", m_nRotate);
		}
		*pReply = Text;

		return true;
	}

	char Action[8];
	int nPointer, x = 0, y = 0;
	if (sscanf (pCommand, "pointer %7s %d %d %d", Action, &nPointer, &x, &y) >= 2)
	{
		TPointerAction PA;
		if (strcmp (Action, "down") == 0)	PA = PointerDown;
		else if (strcmp (Action, "move") == 0)	PA = PointerMove;
		else if (strcmp (Action, "up") == 0)	PA = PointerUp;
		else
		{
			*pReply = "usage: pointer down|move|up N X Y";

			return true;
		}

		if (!m_bControls)
		{
			// the canvas only, at its pixels (buffer = canvas)
			HandleMouse (x, y, PA != PointerUp);
		}
		else
		{
			HandlePointer (nPointer, PA, x, y);
		}
		*pReply = "ok";

		return true;
	}

	if (sscanf (pCommand, "finger %7s %d %d %d", Action, &nPointer, &x, &y) == 4)
	{
		// as a touch screen's: normalized window coordinates, through Run()
		SDL_Event Event;
		memset (&Event, 0, sizeof Event);
		if (strcmp (Action, "down") == 0)	Event.type = SDL_FINGERDOWN;
		else if (strcmp (Action, "move") == 0)	Event.type = SDL_FINGERMOTION;
		else if (strcmp (Action, "up") == 0)	Event.type = SDL_FINGERUP;
		else
		{
			*pReply = "usage: finger down|move|up N X Y";

			return true;
		}

		SDL_GetWindowSize (m_pWindow, &nWidth, &nHeight);
		Event.tfinger.timestamp = SDL_GetTicks ();
		Event.tfinger.touchId = 1;
		Event.tfinger.fingerId = nPointer;
		Event.tfinger.x = (x + 0.5f) / nWidth;
		Event.tfinger.y = (y + 0.5f) / nHeight;
		Event.tfinger.pressure = Event.type == SDL_FINGERUP ? 0.0f : 1.0f;
		Event.tfinger.windowID = SDL_GetWindowID (m_pWindow);
		*pReply = SDL_PushEvent (&Event) == 1 ? "ok" : "error";

		return true;
	}

	if (strncmp (pCommand, "screen ", 7) == 0)
	{
		m_ScreenFile = pCommand + 7;
		m_bScreenOK = false;
		m_bRedraw = true;
		Render (true);
		*pReply = m_bScreenOK ? "ok" : "error";

		return true;
	}

	if (strncmp (pCommand, "winshot ", 8) == 0)
	{
		Render (true);
		*pReply = WindowShot (pCommand + 8) ? "ok" : "error";

		return true;
	}

	return false;
}

void CHostWindow::HandleKey (SDL_Keycode Key, bool bPressed, bool bRepeat)
{
	// encoder turns: one detent per key press (and auto repeat)
	const char *pTurn = nullptr;
	switch (Key)
	{
	// Up / Down: the selection moves with the key; changing a level shown as a
	// vertical bar (the mixer), Up is more (host_up_is_more())
	case SDLK_UP:		pTurn = host_up_is_more () ? "enc r 1" : "enc r -1";	break;
	case SDLK_DOWN:		pTurn = host_up_is_more () ? "enc r -1" : "enc r 1";	break;
	case SDLK_LEFT:		pTurn = "enc r -1";	break;
	case SDLK_RIGHT:	pTurn = "enc r 1";	break;
	case SDLK_PAGEUP:	pTurn = "enc l 1";	break;
	case SDLK_PAGEDOWN:	pTurn = "enc l -1";	break;
	}
	if (pTurn)
	{
		if (bPressed)
		{
			m_pInput->Inject (pTurn);
		}

		return;
	}

	if (bRepeat)
	{
		return;
	}

	// pushes and switches: held as long as the key
	int nBit = -1;
	switch (Key)
	{
	case SDLK_RETURN:
	case SDLK_KP_ENTER:
	case SDLK_SPACE:	nBit = CZynMCP23017::Encoders[3].nSwitch;	break;
	case SDLK_ESCAPE:
	case SDLK_BACKSPACE:	nBit = CZynMCP23017::Encoders[1].nSwitch;	break;
	case SDLK_F1:		nBit = CZynMCP23017::Switches[0];		break;
	case SDLK_F2:		nBit = CZynMCP23017::Switches[1];		break;
	case SDLK_F3:		nBit = CZynMCP23017::Switches[2];		break;
	case SDLK_F4:		nBit = CZynMCP23017::Switches[3];		break;

	case SDLK_F12:
		if (bPressed)
		{
			Screenshot ((SDL_GetModState () & KMOD_SHIFT) != 0);
		}
		return;
	}

	if (nBit >= 0)
	{
		host_board_press (nBit, bPressed);
	}
}

void CHostWindow::HandleMouse (int nWindowX, int nWindowY, bool bPressed)
{
	host_touch_set (bPressed, nWindowX, nWindowY);	// logical renderer coordinates: the canvas
}

void CHostWindow::Replay (void)
{
	if (   m_nReplayPos >= m_Replay.size ()
	    || SDL_TICKS_PASSED (SDL_GetTicks (), m_nReplayNext) == SDL_FALSE)
	{
		return;
	}

	if (m_bReplayHeld)
	{
		if (m_ReplayKeyDown != SDLK_UNKNOWN)
		{
			HandleKey (m_ReplayKeyDown, false, false);
			m_ReplayKeyDown = SDLK_UNKNOWN;
		}
		else if (m_bControls)
		{
			HandlePointer (ReplayPointer, PointerUp, 0, 0);
		}
		else
		{
			HandleMouse (0, 0, false);
		}

		m_bReplayHeld = false;
		m_nReplayNext = SDL_GetTicks () + 400;

		return;
	}

	size_t nEnd = m_Replay.find (',', m_nReplayPos);
	if (nEnd == std::string::npos)
	{
		nEnd = m_Replay.size ();
	}
	std::string Name = m_Replay.substr (m_nReplayPos, nEnd - m_nReplayPos);
	m_nReplayPos = nEnd + 1;

	int x, y;
	if (sscanf (Name.c_str (), "touch:%d:%d", &x, &y) == 2)
	{
		if (m_bControls)
		{
			HandlePointer (ReplayPointer, PointerDown, x + m_nOffsetX, y + m_nOffsetY);
		}
		else
		{
			HandleMouse (x, y, true);
		}
		m_bReplayHeld = true;
		m_nReplayNext = SDL_GetTicks () + 150;		// touched 150 ms

		return;
	}

	SDL_Keycode Key = SDL_GetKeyFromName (Name.c_str ());
	if (Key == SDLK_UNKNOWN)
	{
		LOGWARN ("Replay: unknown key \"%s\"", Name.c_str ());

		return;
	}

	HandleKey (Key, true, false);
	m_ReplayKeyDown = Key;
	m_bReplayHeld = true;
	m_nReplayNext = SDL_GetTicks () + 100;		// key held 100 ms
}

