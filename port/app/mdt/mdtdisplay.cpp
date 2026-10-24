//
// mdtdisplay.cpp
//
#include "mdtdisplay.h"
#include <circle/timer.h>

static const unsigned MinIntervalUs = 20000;	// at most 50 updates per second

CMDTDisplay::CMDTDisplay (CZynScreen *pScreen, boolean bScale)
:	m_pScreen (pScreen),
	m_pEmulator (CILI9341Emulator::Get ()),
	m_bScale (bScale),
	m_nSourceWidth (0),
	m_nSourceHeight (0),
	m_nNum (1),
	m_nDen (1),
	m_nOffsetX (0),
	m_nOffsetY (0),
	m_nLastUpdate (0),
	m_nUpdates (0),
	m_nMaxUpdateUs (0)
{
}

void CMDTDisplay::Poll (void *pParam)
{
	static_cast<CMDTDisplay *> (pParam)->Update ();
}

void CMDTDisplay::SetGeometry (unsigned nWidth, unsigned nHeight)
{
	m_nSourceWidth = nWidth;
	m_nSourceHeight = nHeight;

	m_nNum = m_nDen = 1;
	if (   m_bScale
	    && nWidth * 3 / 2 <= CZynScreen::Width
	    && nHeight * 3 / 2 <= CZynScreen::Height)
	{
		m_nNum = 3;
		m_nDen = 2;
	}

	m_nOffsetX = (CZynScreen::Width - nWidth * m_nNum / m_nDen) / 2;
	m_nOffsetY = (CZynScreen::Height - nHeight * m_nNum / m_nDen) / 2;

	m_pScreen->Fill (0, 0, CZynScreen::Width - 1, CZynScreen::Height - 1, 0x0000);
}

void CMDTDisplay::Update (void)
{
	u64 nNow = CTimer::GetClockTicks64 ();
	if (nNow - m_nLastUpdate < MinIntervalUs)
	{
		return;
	}

	unsigned nWidth = m_pEmulator->GetWidth ();
	unsigned nHeight = m_pEmulator->GetHeight ();
	if (   nWidth > CZynScreen::Width
	    || nHeight > CZynScreen::Height)
	{
		return;		// portrait rotation does not fit
	}

	unsigned sx0, sy0, sx1, sy1;
	if (   nWidth != m_nSourceWidth
	    || nHeight != m_nSourceHeight)
	{
		SetGeometry (nWidth, nHeight);
		m_pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1);	// clear
		sx0 = sy0 = 0;
		sx1 = nWidth - 1;
		sy1 = nHeight - 1;
	}
	else if (!m_pEmulator->GetDirtyRect (&sx0, &sy0, &sx1, &sy1))
	{
		return;
	}

	m_nLastUpdate = nNow;

	// destination rectangle, inclusive
	unsigned dx0 = m_nOffsetX + sx0 * m_nNum / m_nDen;
	unsigned dy0 = m_nOffsetY + sy0 * m_nNum / m_nDen;
	unsigned dx1 = m_nOffsetX + ((sx1 + 1) * m_nNum + m_nDen - 1) / m_nDen - 1;
	unsigned dy1 = m_nOffsetY + ((sy1 + 1) * m_nNum + m_nDen - 1) / m_nDen - 1;

	m_pScreen->SetWindow (dx0, dy0, dx1, dy1);

	unsigned nFill = 0;
	for (unsigned dy = dy0; dy <= dy1; dy++)
	{
		unsigned sy = (dy - m_nOffsetY) * m_nDen / m_nNum;

		for (unsigned dx = dx0; dx <= dx1; dx++)
		{
			unsigned sx = (dx - m_nOffsetX) * m_nDen / m_nNum;
			m_Buffer[nFill++] = m_pEmulator->GetPixel (sx, sy);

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
	if (   m_nSourceWidth == 0
	    || x < m_nOffsetX || y < m_nOffsetY)
	{
		return FALSE;
	}

	unsigned sx = (x - m_nOffsetX) * m_nDen / m_nNum;
	unsigned sy = (y - m_nOffsetY) * m_nDen / m_nNum;
	if (   sx >= m_nSourceWidth
	    || sy >= m_nSourceHeight)
	{
		return FALSE;
	}

	*pX = sx;
	*pY = sy;

	return TRUE;
}
