//
// mdtdisplay.h
//
// Shows the MicroDexed-touch display (ILI9341 emulation, 320 x 240) on the
// ZynScreen (480 x 320), nearest neighbour scaling:
//  fit     keep the aspect ratio, full height (4/3: 426 x 320, centered)
//  fill    stretch to the whole panel (3/2 x 4/3)
//  center  1:1, centered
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
	enum TMode { ModeFit, ModeFill, ModeCenter };

	CMDTDisplay (CZynScreen *pScreen, TMode Mode);

	static TMode ModeFromString (const char *pMode);	// "fit", "fill", "center"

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
	TMode m_Mode;

	unsigned m_nSourceWidth, m_nSourceHeight;	// 0: not yet shown
	unsigned m_nNumX, m_nDenX;			// scale factors
	unsigned m_nNumY, m_nDenY;
	unsigned m_nOffsetX, m_nOffsetY;

	u64 m_nLastUpdate;
	unsigned m_nUpdates;
	unsigned m_nMaxUpdateUs;

	static const unsigned BufferPixels = 8192;
	u16 m_Buffer[BufferPixels];
};

#endif
