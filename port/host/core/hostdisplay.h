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

extern "C" int circle_touch_read (int *pX, int *pY);

// the window's touch at native canvas pixels (any thread)
void host_touch_set (bool bTouched, int nCanvasX, int nCanvasY);

// test automation: a touch at sketch coordinates for nMs (any thread)
void host_touch_inject (unsigned x, unsigned y, unsigned nMs);

// the canvas as PNG
bool host_screenshot_png (const char *pFileName);

// RGB565 pixels as PNG (nStride in pixels), e.g. a window's buffer
bool host_png_write_rgb565 (const char *pFileName, const uint16_t *pPixels, unsigned nStride,
			    unsigned nWidth, unsigned nHeight);

#endif
