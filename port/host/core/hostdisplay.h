//
// hostdisplay.h
//
// Display and touch of the host builds, independent of the window system:
// the touch the sketch reads (circle_touch_read(), XPT2046_Touchscreen.cpp),
// set from the window's events or injected by the control port, and PNG
// screenshots of the native canvas (CILI9341Emulator, 480 x 320).
//
#ifndef _hostdisplay_h
#define _hostdisplay_h

#include <stdint.h>

#include <stdint.h>

extern "C" int circle_touch_read (int *pX, int *pY);
// the other fingers of the same moment (the last circle_touch_read()): x, y
// pairs, returns their number (MDT's virtual keyboard, touch.cpp)
extern "C" int circle_touch_more (int16_t *pXY, int nMax);

// the window's touch at native canvas pixels (any thread)
void host_touch_set (bool bTouched, int nCanvasX, int nCanvasY);

// the same for touchscreens with several fingers (any thread). nID: any number
// that stays the same while the finger is down. The finger that was down first
// is MDT's touch; when it is lifted, the next one takes over. Returns false for
// a finger that is not known (or one too many)
enum THostTouch { HostTouchDown, HostTouchMove, HostTouchUp };
bool host_touch_finger (int64_t nID, THostTouch Action, int nCanvasX, int nCanvasY);
void host_touch_clear (void);		// all fingers are lifted

// test automation: a touch at sketch coordinates for nMs (any thread)
void host_touch_inject (unsigned x, unsigned y, unsigned nMs);
// more fingers for the injected touch: x, y pairs (call it before)
void host_touch_inject_more (const int *pXY, unsigned nFingers);

// the canvas as PNG
bool host_screenshot_png (const char *pFileName);

// RGB565 pixels as PNG (nStride in pixels), e.g. a window's buffer
bool host_png_write_rgb565 (const char *pFileName, const uint16_t *pPixels, unsigned nStride,
			    unsigned nWidth, unsigned nHeight);

#endif
