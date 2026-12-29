//
// drmdisplay.h
//
// The display without SDL video, for devices without a usable GPU (Mesa's
// llvmpipe drawing SDL's window costs cores there): a DRM dumb buffer in the
// panel's mode, set once; every change of the canvas (its dirty rectangle) or
// of the on-screen controls' margins is written into it in place, rotated
// (0/90/180/270, clockwise as --rotate) and scaled by an integer factor,
// RGB565 -> XRGB8888, then drmModeDirtyFB for the changed area (panels that
// only refresh on request). Touch from evdev (multitouch slots, or
// single-touch), mapped back through the rotation and the scale to the canvas
// and the controls (as linux/hostwindow.cpp does with SDL's events).
//   --display drm[:/dev/dri/cardN]     the first connected connector, its preferred mode
//   --display drm-sim:WxH              a W x H panel in memory (tests: "screen")
//   --display fb[:/dev/fbN]            a framebuffer device (fbtft SPI panels: the
//                                      Zynthian V4's piscreen2r), RGB565 or XRGB8888;
//                                      default the first fbtft one (name fb_*), else fb0
//   --touch auto|none|/dev/input/eventN[:flip-x][:flip-y][:swap-xy]
//
#ifndef _drmdisplay_h
#define _drmdisplay_h

#include "hostcontrols.h"
#include <stdint.h>
#include <string>
#include <vector>
#include <xf86drmMode.h>

class CMDTInput;

class CHostDRM
{
public:
	CHostDRM (CMDTInput *pInput);
	~CHostDRM (void);

	// pDisplay: "drm", "drm:/dev/dri/card1" or "drm-sim:1080x1920"; pTouch:
	// "auto", "none" or an evdev device; nControls: 1 on, 0 off, -1 with a touch device
	bool Initialize (const char *pDisplay, unsigned nRotate, const char *pTouch, int nControls);

	void SetMaxFPS (unsigned nFPS)		{ m_nMinFrameMs = nFPS ? 1000 / nFPS : 0; }
	void SetPollHandler (void (*pHandler) (void *pParam), void *pParam)
						{ m_pPollHandler = pHandler; m_pPollParam = pParam; }

	// events and display updates, does not return
	void Run (void);

	// control port (test aids):
	//   window                       panel, rotation, buffer, scale, offset, controls, presents, uploads
	//   winshot FILE                 the buffer (canvas and controls, unrotated) as PNG
	//   screen FILE                  the panel's buffer (rotated, scaled) as PNG
	//   pointer down|move|up N X Y   pointer N at buffer pixels
	//   touch down|move|up N X Y     a touch at panel pixels (through the rotation and scale)
	bool HandleCommand (const char *pCommand, std::string *pReply);

private:
	struct TClip { uint16_t x1, y1, x2, y2; };	// drm_clip_rect

	bool OpenDRM (const char *pCard);
	bool OpenFB (const char *pDevice);		// nullptr: the first fbtft one
	void CopyToFB (const TClip &Clip);		// the shadow panel's area to the fb
	bool OpenTouch (const char *pTouch);
	void Layout (void);
	void Render (bool bForce);
	// buffer pixels x, y, w, h to the panel (rotated, scaled) and their dirty area
	void Blit (int x, int y, int w, int h);
	void Flush (void);				// page flip, else drmModeDirtyFB of the blitted areas
	// page flips: wait until the last flip is on the panel, then bring the
	// back buffer up to date (the last frame's areas from the front buffer)
	void BeginFrame (void);
	bool WaitFlip (int nTimeoutMs);
	static void FlipHandler (int fd, unsigned nFrame, unsigned nSec, unsigned nUSec, void *pParam);
	void ReadTouch (void);
	// panel pixels -> buffer pixels (false: outside the buffer's area)
	bool PanelToBuffer (int px, int py, int *pX, int *pY) const;
	enum TAction { ActionDown, ActionMove, ActionUp };
	void HandlePointer (int nPointer, TAction Action, int x, int y);

private:
	CMDTInput *m_pInput;
	unsigned m_nRotate;

	// the panel
	int m_nFD = -1;					// DRM device, -1: simulated
	uint32_t m_nConnector = 0, m_nCRTC = 0, m_nFB = 0, m_nHandle = 0;
	uint32_t *m_pPanel = nullptr;			// XRGB8888, m_nPitch bytes per line: drawn into
	// two dumb buffers shown by page flips (vsynced, no tearing); m_pPanel is
	// the back one. Without flips (a driver refusing them, MDT_DRM_FLIP=0):
	// one buffer, the scanout itself, and drmModeDirtyFB
	struct TBuffer { uint32_t nHandle = 0, nFB = 0; uint32_t *pPixels = nullptr; };
	TBuffer m_Buf[2];
	unsigned m_nBack = 0;
	bool m_bFlip = false, m_bFlipPending = false, m_bFrameOpen = false;
	drmModeModeInfo m_Mode = {};
	unsigned m_nFlips = 0, m_nFlipTimeouts = 0;
	size_t m_nPanelSize = 0;
	int m_nPanelWidth = 0, m_nPanelHeight = 0;
	unsigned m_nPitch = 0;
	std::vector<uint32_t> m_SimPanel;		// drm-sim, fb: the panel (XRGB8888)
	// fb: the device, mapped; m_SimPanel's changed areas are copied into it
	int m_nFBFD = -1;
	uint8_t *m_pFB = nullptr;
	size_t m_nFBSize = 0;
	unsigned m_nFBPitch = 0, m_nFBBits = 0;
	std::string m_FBName;
	std::vector<TClip> m_Clips, m_PrevClips;	// this frame's, the last flipped frame's

	// the buffer (canvas and controls, RGB565) and where it is on the panel
	bool m_bControls = false;
	CHostControls m_Controls;
	std::vector<uint16_t> m_Buffer;
	int m_nBufferWidth = 0, m_nBufferHeight = 0;
	int m_nOffsetX = 0, m_nOffsetY = 0;		// the canvas in the buffer
	int m_nLogicalWidth = 0, m_nLogicalHeight = 0;	// the panel as seen (rotated)
	int m_nScale = 1;
	int m_nOriginX = 0, m_nOriginY = 0;		// the buffer on the logical panel
	unsigned m_nGeneration = ~0U;
	bool m_bDisplayOn = true;
	bool m_bRedraw = true;
	unsigned m_nMinFrameMs = 33;
	unsigned m_nLastPresentMs = 0;
	unsigned m_nPresents = 0, m_nUploadPixels = 0;

	// touch
	int m_nTouchFD = -1;
	bool m_bMultiTouch = false;
	int m_nTouchMinX = 0, m_nTouchMaxX = 0, m_nTouchMinY = 0, m_nTouchMaxY = 0;
	bool m_bTouchFlipX = false, m_bTouchFlipY = false, m_bTouchSwapXY = false;	// device -> panel
	static const int MaxSlots = 10;
	struct TSlot { int nID = -1, x = 0, y = 0; bool bDown = false, bChanged = false; };
	TSlot m_Slot[MaxSlots];
	int m_nSlot = 0;

	void (*m_pPollHandler) (void *pParam) = nullptr;
	void *m_pPollParam = nullptr;
};

#endif
