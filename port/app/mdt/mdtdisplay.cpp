//
// mdtdisplay.cpp
//
#include "mdtdisplay.h"
#include <circle/timer.h>

static const unsigned MinIntervalUs = 20000;	// at most 50 updates per second

CMDTDisplay::CMDTDisplay (CZynScreen *pScreen)
:	m_pScreen (pScreen),
	m_pEmulator (CILI9341Emulator::Get ()),
	m_nLastUpdate (0),
	m_nUpdates (0),
	m_nMaxUpdateUs (0)
{
	static_assert (CILI9341Emulator::NativeWidth == CZynScreen::Width
		       && CILI9341Emulator::NativeHeight == CZynScreen::Height,
		       "the emulation renders for this panel");
}

void CMDTDisplay::Poll (void *pParam)
{
	static_cast<CMDTDisplay *> (pParam)->Update ();
}

void CMDTDisplay::Update (void)
{
	u64 nNow = CTimer::GetClockTicks64 ();
	if (nNow - m_nLastUpdate < MinIntervalUs)
	{
		return;
	}

	unsigned sx0, sy0, sx1, sy1;
	if (!m_pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1))
	{
		return;
	}

	m_nLastUpdate = nNow;

	// the native blocks of the logical rectangle, inclusive
	unsigned dx0 = m_pEmulator->NativeX (sx0);
	unsigned dy0 = m_pEmulator->NativeY (sy0);
	unsigned dx1 = m_pEmulator->NativeX (sx1 + 1) - 1;
	unsigned dy1 = m_pEmulator->NativeY (sy1 + 1) - 1;
	if (dx1 >= CZynScreen::Width) dx1 = CZynScreen::Width - 1;
	if (dy1 >= CZynScreen::Height) dy1 = CZynScreen::Height - 1;

	m_pScreen->SetWindow (dx0, dy0, dx1, dy1);

	unsigned nFill = 0;
	for (unsigned dy = dy0; dy <= dy1; dy++)
	{
		const u16 *pRow = m_pEmulator->GetNativeRow (dy);
		for (unsigned dx = dx0; dx <= dx1; dx++)
		{
			m_Buffer[nFill++] = pRow[dx];

			if (nFill == BufferPixels)
			{
				m_pScreen->WritePixels (m_Buffer, nFill);
				nFill = 0;
			}
		}
	}

	if (nFill)
	{
		m_pScreen->WritePixels (m_Buffer, nFill);
	}

	m_nUpdates++;
	unsigned nUs = (unsigned) (CTimer::GetClockTicks64 () - nNow);
	if (nUs > m_nMaxUpdateUs)
	{
		m_nMaxUpdateUs = nUs;
	}
}

boolean CMDTDisplay::PanelToSketch (unsigned x, unsigned y, unsigned *pX, unsigned *pY) const
{
	if (x >= CZynScreen::Width || y >= CZynScreen::Height)
	{
		return FALSE;
	}

	*pX = x * m_pEmulator->GetWidth () / CZynScreen::Width;
	*pY = y * m_pEmulator->GetHeight () / CZynScreen::Height;

	return TRUE;
}
