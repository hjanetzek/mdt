//
// mdtdisplay.h
//
// Shows the MicroDexed-touch display on the ZynScreen: the ILI9341
// emulation renders at the panel's resolution (480 x 320), Update() copies
// the changed area. Runs on the monitor core.
//
#ifndef _mdtdisplay_h
#define _mdtdisplay_h

#include "zynscreen.h"
#include "ili9341emu.h"
#include <circle/types.h>

class CMDTDisplay
{
public:
	CMDTDisplay (CZynScreen *pScreen);

	void Update (void);

	static void Poll (void *pParam);

	// panel coordinates to sketch coordinates (e.g. touch), FALSE if outside
	boolean PanelToSketch (unsigned x, unsigned y, unsigned *pX, unsigned *pY) const;

	unsigned GetUpdates (void) const	{ return m_nUpdates; }
	unsigned GetMaxUpdateUs (void) const	{ return m_nMaxUpdateUs; }

private:
	CZynScreen *m_pScreen;
	CILI9341Emulator *m_pEmulator;

	u64 m_nLastUpdate;
	unsigned m_nUpdates;
	unsigned m_nMaxUpdateUs;

	static const unsigned BufferPixels = 8192;
	u16 m_Buffer[BufferPixels];
};

#endif
