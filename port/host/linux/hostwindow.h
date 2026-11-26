//
// hostwindow.h
//
// The MicroDexed-touch display, touch, encoders and switches in an SDL
// window (Linux build; main thread, "core" 2):
//  - the native canvas of CILI9341Emulator (480 x 320), scaled
//  - mouse: touch (core/hostdisplay.h)
//  - keys (see Help): the Zynthian V4 encoders and S1..S4, through the
//    virtual MCP23017 (hostboard.h) and CMDTInput::Inject()
//  - with on-screen controls (--controls, default with a touch screen): the
//    canvas centred in a buffer of the window's aspect ratio, the encoder
//    strips and S1..S4 in its margins (core/hostcontrols.h, as on Android);
//    the mouse and each finger go either to the canvas (one) or the controls
//  - rotation (--rotate, e.g. a portrait panel without a compositor, kmsdrm):
//    the buffer (or the canvas) is laid out for the rotated window and drawn
//    rotated clockwise; pointers map back through the inverse rotation
//
#ifndef _hostwindow_h
#define _hostwindow_h

#include "mdtinput.h"
#include "hostcontrols.h"
#include <SDL.h>
#include <string>
#include <vector>

class CHostWindow
{
public:
	CHostWindow (CMDTInput *pInput);

	// nControls: on-screen controls, 1: on, 0: off, -1: if SDL knows a touch
	// device (or with the first finger on the window)
	// nRotate: 0, 90, 180 or 270 degrees clockwise on the screen
	bool Initialize (unsigned nScale, int nControls = -1, unsigned nRotate = 0,
			 int nCursor = -1);	// nControls, nCursor: -1 auto, 0 off, 1 on

	// events and display updates until the window is closed
	void Run (void);

	// test aid: comma separated key names (SDL_GetKeyFromName) and
	// "touch:X:Y" (canvas pixels; with the controls outside the canvas too,
	// e.g. touch:-40:250 is in the left margin), one after another,
	// starting after nDelayMs
	void SetReplay (const char *pKeys, unsigned nDelayMs);

	// called on every pass of Run(), e.g. the control port
	void SetPollHandler (void (*pHandler) (void *pParam), void *pParam);

	// the window's control port commands (test aids, CHostControl::SetCommandHandler()):
	//   window                       the layout: window, buffer, canvas, the controls' rectangles
	//   window WxH                   resizes the window (e.g. as maximized by the compositor)
	//   pointer down|move|up N X Y   pointer N (e.g. 100) at buffer pixels, routed as the mouse
	//   finger down|move|up N X Y    an SDL finger event N at window pixels (through the
	//                                rotation, as a touch screen's)
	//   winshot FILE                 the window's buffer (with the controls, unrotated) as PNG
	//   screen FILE                  the window as presented (rotated), read back from the renderer
	bool HandleCommand (const char *pCommand, std::string *pReply);

	static const char Help[];

private:
	void HandleKey (SDL_Keycode Key, bool bPressed, bool bRepeat);
	void HandleMouse (int nWindowX, int nWindowY, bool bPressed);

	// with the controls: a pointer at buffer pixels to the canvas or the controls
	enum TPointerAction { PointerDown, PointerMove, PointerUp };
	void HandlePointer (int nPointer, TPointerAction Action, int x, int y);
	void HandleFinger (const SDL_TouchFingerEvent &Event, TPointerAction Action);

	void EnableControls (void);
	void Layout (void);		// the buffer for the window's size
	void SetLogicalSize (void);	// the renderer's: the (rotated) buffer
	void Present (void);		// the texture, rotated, and SDL_RenderPresent()
	void ToBuffer (int *pX, int *pY) const;		// renderer logical -> buffer pixels
	void Render (void);
	bool WindowShot (const char *pFileName);
	bool ReadScreen (const char *pFileName);
	void Screenshot (bool bWindow);		// mdt[-window]-N.png

	void Replay (void);

private:
	CMDTInput *m_pInput;
	unsigned m_nScale;
	unsigned m_nRotate;		// 0, 90, 180, 270
	std::string m_ScreenFile;	// "screen": read back at the next present
	bool m_bScreenOK;

	SDL_Window *m_pWindow;
	SDL_Renderer *m_pRenderer;
	SDL_Texture *m_pTexture;

	unsigned m_nGeneration;
	unsigned m_nScreenshots;

	// on-screen controls (m_bControls), in the margins of the buffer
	bool m_bControls;
	bool m_bAutoControls;			// on with the first finger
	CHostControls m_Controls;
	std::vector<uint16_t> m_Buffer;
	int m_nWindowWidth, m_nWindowHeight;
	int m_nBufferWidth, m_nBufferHeight;
	int m_nOffsetX, m_nOffsetY;		// of the canvas in the buffer
	bool m_bDisplayOn;
	bool m_bRedraw;			// the window needs a present
	unsigned m_nPresents;		// test aid ("window")
	int m_nCanvasPointer;			// the pointer on the canvas, -1: none

	std::string m_Replay;
	size_t m_nReplayPos;
	Uint32 m_nReplayNext;
	void (*m_pPollHandler) (void *pParam);
	void *m_pPollParam;

	SDL_Keycode m_ReplayKeyDown;
	bool m_bReplayHeld;
};

#endif
