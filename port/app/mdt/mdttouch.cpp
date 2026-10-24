//
// mdttouch.cpp
//
#include "mdttouch.h"
#include <circle/string.h>
#include <circle/util.h>
#include <circle/timer.h>
#include <stdlib.h>

static const unsigned MinPressure = 200;	// Z1 + 4095 - Z2, below: noise

CMDTTouch *CMDTTouch::s_pThis = nullptr;

// MicroDexed-touch "C" linkage hook (XPT2046_Touchscreen.cpp)
extern "C" int circle_touch_read (int *pX, int *pY)
{
	return CMDTTouch::Get () && CMDTTouch::Get ()->Read (pX, pY);
}

CMDTTouch::CMDTTouch (CZynTouch *pTouch, CMDTDisplay *pDisplay)
:	m_pTouch (pTouch),
	m_pDisplay (pDisplay),
	m_bSwap (TRUE),			// Zynthian OS: swapxy=1
	m_nX0 (3900), m_nX1 (200),	// uncalibrated guess
	m_nY0 (3900), m_nY1 (200),
	m_nRawX (0), m_nRawY (0), m_nRawZ (0),
	m_nPanelX (-1), m_nPanelY (-1),
	m_nState (0),
	m_nInjectedState (0),
	m_nInjectedUntil (0)
{
	s_pThis = this;
}

void CMDTTouch::SetCalibration (const char *pString)
{
	if (!pString)
	{
		return;
	}

	int Values[5];
	unsigned n = 0;
	const char *p = pString;
	while (n < 5 && *p)
	{
		char *pEnd;
		Values[n++] = (int) strtol (p, &pEnd, 10);
		if (*pEnd != ',')
		{
			break;
		}
		p = pEnd + 1;
	}

	if (n == 5 && Values[2] != Values[1] && Values[4] != Values[3])
	{
		m_bSwap = Values[0] != 0;
		m_nX0 = Values[1], m_nX1 = Values[2];
		m_nY0 = Values[3], m_nY1 = Values[4];
	}
}

void CMDTTouch::Inject (unsigned x, unsigned y, unsigned nMs)
{
	m_nInjectedState = 0;
	m_nInjectedUntil = CTimer::GetClockTicks64 () + nMs * 1000ULL;
	__atomic_store_n (&m_nInjectedState, 1u << 31 | (x & 0x7FFF) << 16 | (y & 0xFFFF), __ATOMIC_RELEASE);
}

void CMDTTouch::Update (void)
{
	u32 nInjected = __atomic_load_n (&m_nInjectedState, __ATOMIC_ACQUIRE);
	if (nInjected)
	{
		if (CTimer::GetClockTicks64 () < m_nInjectedUntil)
		{
			__atomic_store_n (&m_nState, nInjected, __ATOMIC_RELEASE);

			return;
		}

		m_nInjectedState = 0;
		m_nState = 0;
	}

	unsigned nX, nY, nZ;
	if (   !m_pTouch->Read (&nX, &nY, &nZ)
	    || nZ < MinPressure)
	{
		m_nState = 0;

		return;
	}

	m_nRawX = nX;
	m_nRawY = nY;
	m_nRawZ = nZ;

	int nA = m_bSwap ? nY : nX;	// drives panel x
	int nB = m_bSwap ? nX : nY;	// drives panel y
	int px = (nA - m_nX0) * (int) (CZynScreen::Width - 1) / (m_nX1 - m_nX0);
	int py = (nB - m_nY0) * (int) (CZynScreen::Height - 1) / (m_nY1 - m_nY0);
	px = px < 0 ? 0 : (px >= (int) CZynScreen::Width ? CZynScreen::Width - 1 : px);
	py = py < 0 ? 0 : (py >= (int) CZynScreen::Height ? CZynScreen::Height - 1 : py);
	m_nPanelX = px;
	m_nPanelY = py;

	unsigned sx, sy;
	if (!m_pDisplay->PanelToSketch (px, py, &sx, &sy))
	{
		m_nState = 0;		// outside the sketch's image (border)

		return;
	}

	__atomic_store_n (&m_nState, 1u << 31 | sx << 16 | sy, __ATOMIC_RELEASE);
}

boolean CMDTTouch::Read (int *pX, int *pY) const
{
	u32 nState = __atomic_load_n (&m_nState, __ATOMIC_ACQUIRE);
	if (!(nState & 1u << 31))
	{
		return FALSE;
	}

	*pX = (nState >> 16) & 0x7FFF;
	*pY = nState & 0xFFFF;

	return TRUE;
}

void CMDTTouch::GetStatus (CString *pStatus) const
{
	int sx = -1, sy = -1;
	boolean bTouched = Read (&sx, &sy);

	pStatus->Format ("touched=%d raw_x=%u raw_y=%u raw_z=%u panel_x=%d panel_y=%d sketch_x=%d sketch_y=%d"
			 " cal=%d,%d,%d,%d,%d",
			 bTouched ? 1 : 0, m_nRawX, m_nRawY, m_nRawZ, m_nPanelX, m_nPanelY, sx, sy,
			 m_bSwap ? 1 : 0, m_nX0, m_nX1, m_nY0, m_nY1);
}
