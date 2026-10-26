//
// hostwindow.h
//
// The MicroDexed-touch display, touch, encoders and switches in an SDL
// window (main thread, "core" 2):
//  - the native canvas of CILI9341Emulator (480 x 320), scaled
//  - mouse: touch (sketch coordinates through circle_touch_read())
//  - keys (see Help): the Zynthian V4 encoders and S1..S4, through the
//    virtual MCP23017 (hostboard.h) and CMDTInput::Inject()
//
#ifndef _hostwindow_h
#define _hostwindow_h

#include "mdtinput.h"
#include <SDL.h>
#include <string>

extern "C" int circle_touch_read (int *pX, int *pY);

class CHostWindow
{
public:
	CHostWindow (CMDTInput *pInput);

	bool Initialize (unsigned nScale);

	// events and display updates until the window is closed
	void Run (void);

	// test aid: comma separated key names (SDL_GetKeyFromName) and
	// "touch:X:Y" (canvas pixels), one after another, starting after nDelayMs
	void SetReplay (const char *pKeys, unsigned nDelayMs);

	// the canvas as PNG
	static bool SaveScreenshot (const char *pFileName);

	// test automation: a touch at sketch coordinates for nMs (any thread)
	static void InjectTouch (unsigned x, unsigned y, unsigned nMs);

	// called on every pass of Run(), e.g. the control port
	void SetPollHandler (void (*pHandler) (void *pParam), void *pParam);

	static const char Help[];

private:
	void HandleKey (SDL_Keycode Key, bool bPressed, bool bRepeat);
	void HandleMouse (int nWindowX, int nWindowY, bool bPressed);
	void Replay (void);

private:
	CMDTInput *m_pInput;
	unsigned m_nScale;

	SDL_Window *m_pWindow;
	SDL_Renderer *m_pRenderer;
	SDL_Texture *m_pTexture;

	unsigned m_nGeneration;
	unsigned m_nScreenshots;

	std::string m_Replay;
	size_t m_nReplayPos;
	Uint32 m_nReplayNext;
	void (*m_pPollHandler) (void *pParam);
	void *m_pPollParam;

	SDL_Keycode m_ReplayKeyDown;
	bool m_bReplayHeld;
};

#endif
