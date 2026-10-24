//
// mdtdisplay.h
//
// Shows the MicroDexed-touch display (ILI9341 emulation, 320 x 240) on the
// ZynScreen (480 x 320): scaled by 1.5 (nearest neighbour) or 1:1 centered.
// Update() runs on the monitor core and sends only the changed area.
//
#ifndef _mdtdisplay_h
#define _mdtdisplay_h

#include "zynscreen.h"
#include "ili9341emu.h"
#include <circle/types.h>

class CMDTDisplay
{
public:
	CMDTDisplay (CZynScreen *pScreen, boolean bScale);

	void Update (void);

	static void Poll (void *pParam);	// for CCrashLog::MonitorRun()

	// panel coordinates to sketch coordinates (e.g. touch), FALSE if outside
	boolean PanelToSketch (unsigned x, unsigned y, unsigned *pX, unsigned *pY) const;

	unsigned GetUpdates (void) const	{ return m_nUpdates; }
	unsigned GetMaxUpdateUs (void) const	{ return m_nMaxUpdateUs; }

private:
	void SetGeometry (unsigned nWidth, unsigned nHeight);

private:
	CZynScreen *m_pScreen;
	CILI9341Emulator *m_pEmulator;
	boolean m_bScale;

	unsigned m_nSourceWidth, m_nSourceHeight;	// 0: not yet shown
	unsigned m_nNum, m_nDen;			// scale factor
	unsigned m_nOffsetX, m_nOffsetY;

	u64 m_nLastUpdate;
	unsigned m_nUpdates;
	unsigned m_nMaxUpdateUs;

	static const unsigned BufferPixels = 8192;
	u16 m_Buffer[BufferPixels];
};

#endif
