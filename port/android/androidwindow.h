//
// androidwindow.h
//
// The MicroDexed-touch display and touch in the activity's window (Android
// build; the main thread, "core" 2): the native canvas of CILI9341Emulator
// (480 x 320, RGB565) is copied into the window's buffer, which has the
// window's aspect ratio (the canvas centred, the margins black) and is
// scaled by the system. Touches in the canvas go to the sketch.
//
#ifndef _androidwindow_h
#define _androidwindow_h

#include <android/native_window.h>
#include <android/input.h>

class CAndroidWindow
{
public:
	void SetWindow (ANativeWindow *pWindow);	// nullptr: gone

	// copies the canvas if it changed (or bForce)
	void Update (bool bForce = false);

	// a motion event; true if handled
	bool HandleMotion (const AInputEvent *pEvent);

private:
	ANativeWindow *m_pWindow = nullptr;
	int m_nWindowWidth = 0, m_nWindowHeight = 0;	// pixels
	int m_nBufferWidth = 0, m_nBufferHeight = 0;
	int m_nOffsetX = 0, m_nOffsetY = 0;		// of the canvas in the buffer
	unsigned m_nGeneration = ~0U;
	bool m_bDisplayOn = true;
};

#endif
