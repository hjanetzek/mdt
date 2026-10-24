//
// mdttouch.h
//
// ZynScreen touch for MicroDexed-touch: the ADS7846 is read on the display
// core (shared SPI), calibrated to panel coordinates and mapped through the
// display scaling to the sketch's 320 x 240. The sketch's XPT2046 driver
// fetches the result with circle_touch_read().
//
// Calibration: raw ADC value at the panel edges, per panel axis, and which
// ADC channel drives the panel x axis. "touchcal=swap,x0,x1,y0,y1" in
// cmdline.txt overrides the default (swap 1: panel x from the Y channel).
//
#ifndef _mdttouch_h
#define _mdttouch_h

#include "zyntouch.h"
#include "mdtdisplay.h"
#include <circle/string.h>
#include <circle/types.h>

class CMDTTouch
{
public:
	CMDTTouch (CZynTouch *pTouch, CMDTDisplay *pDisplay);

	void SetCalibration (const char *pString);	// "swap,x0,x1,y0,y1"

	void Update (void);			// on the display core, every ~10 ms

	// for the "touch" debug command
	void GetStatus (CString *pStatus) const;

	static CMDTTouch *Get (void)		{ return s_pThis; }

	// sketch coordinates of the current touch, FALSE if not touched
	boolean Read (int *pX, int *pY) const;

	// test automation: a touch at sketch coordinates for nMs (core 0)
	void Inject (unsigned x, unsigned y, unsigned nMs);

private:
	CZynTouch *m_pTouch;
	CMDTDisplay *m_pDisplay;

	boolean m_bSwap;
	int m_nX0, m_nX1, m_nY0, m_nY1;

	// last measurement (debugging)
	volatile unsigned m_nRawX, m_nRawY, m_nRawZ;
	volatile int m_nPanelX, m_nPanelY;

	// current touch for the sketch: packed (touched, x, y)
	volatile u32 m_nState;

	volatile u32 m_nInjectedState;		// 0: none
	volatile u64 m_nInjectedUntil;		// CTimer::GetClockTicks64 ()

	static CMDTTouch *s_pThis;
};

#endif
