//
// ili9341emu.cpp
//
// ILI9341 controller emulation, see ili9341emu.h.
//
#include "ili9341emu.h"
#include <string.h>

CILI9341Emulator *CILI9341Emulator::s_pThis = nullptr;

static CILI9341Emulator s_Emulator;	// the one display of MicroDexed-touch

CILI9341Emulator::CILI9341Emulator (void)
:	m_ucCommand (0),
	m_nDataBytes (0),
	m_nStartColumn (0),
	m_nEndColumn (Columns - 1),
	m_nStartPage (0),
	m_nEndPage (Rows - 1),
	m_nColumn (0),
	m_nPage (0),
	m_bMX (false),
	m_bMY (false),
	m_bMV (false),
	m_bInverted (false),
	m_bDisplayOn (false),
	m_ucBrightness (0xFF),
	m_nGeneration (0),
	m_bWindowWritten (false),
	m_nDirtyLock (0),
	m_bDirty (false),
	m_nDirtyX0 (0), m_nDirtyY0 (0), m_nDirtyX1 (0), m_nDirtyY1 (0)
{
	memset (m_Memory, 0, sizeof m_Memory);

	s_pThis = this;
}

CILI9341Emulator *CILI9341Emulator::Get (void)
{
	return s_pThis;
}

void CILI9341Emulator::Command (uint8_t ucCommand)
{
	if (m_bWindowWritten)
	{
		MarkWindowDirty ();
	}

	m_ucCommand = ucCommand;
	m_nDataBytes = 0;

	switch (ucCommand)
	{
	case RAMWR:
		m_nColumn = m_nStartColumn;
		m_nPage = m_nStartPage;
		break;

	case INVOFF:	m_bInverted = false;	break;
	case INVON:	m_bInverted = true;	break;
	case DISPOFF:	m_bDisplayOn = false;	break;
	case DISPON:	m_bDisplayOn = true;	break;

	default:
		break;
	}
}

void CILI9341Emulator::Data8 (uint8_t ucData)
{
	switch (m_ucCommand)
	{
	case CASET:
	case PASET:
		if (m_nDataBytes < 4)
		{
			m_Data[m_nDataBytes++] = ucData;
		}
		if (m_nDataBytes == 4)
		{
			unsigned nStart = m_Data[0] << 8 | m_Data[1];
			unsigned nEnd = m_Data[2] << 8 | m_Data[3];
			if (m_ucCommand == CASET)
			{
				m_nStartColumn = nStart;
				m_nEndColumn = nEnd;
			}
			else
			{
				m_nStartPage = nStart;
				m_nEndPage = nEnd;
			}
			m_nDataBytes = 5;	// ignore further bytes
		}
		break;

	case RAMWR:
	case RAMWRC:
		m_Data[m_nDataBytes++] = ucData;
		if (m_nDataBytes == 2)
		{
			m_nDataBytes = 0;
			WritePixel (m_Data[0] << 8 | m_Data[1]);
		}
		break;

	case MADCTL:
		m_bMY = !!(ucData & 0x80);
		m_bMX = !!(ucData & 0x40);
		m_bMV = !!(ucData & 0x20);
		MarkAllDirty ();	// the image as seen through the new mapping
		break;

	case VMCTR2:
		m_ucBrightness = ucData;
		break;

	default:
		break;
	}
}

// MCU column/page to frame memory: exchange (MV), then mirror (MX, MY)
unsigned CILI9341Emulator::MemoryIndex (unsigned nColumn, unsigned nPage) const
{
	unsigned x = m_bMV ? nPage : nColumn;
	unsigned y = m_bMV ? nColumn : nPage;

	if (m_bMX)
	{
		x = Columns - 1 - x;
	}

	if (m_bMY)
	{
		y = Rows - 1 - y;
	}

	return y * Columns + x;
}

void CILI9341Emulator::WritePixel (uint16_t usColor)
{
	if (   m_nColumn < GetWidth ()
	    && m_nPage < GetHeight ())
	{
		m_Memory[MemoryIndex (m_nColumn, m_nPage)] = usColor;
	}

	m_bWindowWritten = true;

	if (++m_nColumn > m_nEndColumn)
	{
		m_nColumn = m_nStartColumn;

		if (++m_nPage > m_nEndPage)
		{
			m_nPage = m_nStartPage;

			MarkWindowDirty ();	// window complete
		}
	}

	m_nGeneration++;
}

void CILI9341Emulator::MarkWindowDirty (void)
{
	m_bWindowWritten = false;

	unsigned nWidth = GetWidth ();
	unsigned nHeight = GetHeight ();
	if (   m_nStartColumn >= nWidth || m_nStartPage >= nHeight
	    || m_nEndColumn < m_nStartColumn || m_nEndPage < m_nStartPage)
	{
		return;
	}

	unsigned x1 = m_nEndColumn < nWidth ? m_nEndColumn : nWidth - 1;
	unsigned y1 = m_nEndPage < nHeight ? m_nEndPage : nHeight - 1;

	while (__atomic_exchange_n (&m_nDirtyLock, 1, __ATOMIC_ACQUIRE))
	{
		// spin
	}

	if (!m_bDirty)
	{
		m_nDirtyX0 = m_nStartColumn;
		m_nDirtyY0 = m_nStartPage;
		m_nDirtyX1 = x1;
		m_nDirtyY1 = y1;
		m_bDirty = true;
	}
	else
	{
		if (m_nStartColumn < m_nDirtyX0) m_nDirtyX0 = m_nStartColumn;
		if (m_nStartPage < m_nDirtyY0) m_nDirtyY0 = m_nStartPage;
		if (x1 > m_nDirtyX1) m_nDirtyX1 = x1;
		if (y1 > m_nDirtyY1) m_nDirtyY1 = y1;
	}

	__atomic_store_n (&m_nDirtyLock, 0, __ATOMIC_RELEASE);
}

void CILI9341Emulator::MarkAllDirty (void)
{
	while (__atomic_exchange_n (&m_nDirtyLock, 1, __ATOMIC_ACQUIRE))
	{
		// spin
	}

	m_nDirtyX0 = 0;
	m_nDirtyY0 = 0;
	m_nDirtyX1 = GetWidth () - 1;
	m_nDirtyY1 = GetHeight () - 1;
	m_bDirty = true;

	__atomic_store_n (&m_nDirtyLock, 0, __ATOMIC_RELEASE);
}

bool CILI9341Emulator::GetDirtyRect (unsigned *pX0, unsigned *pY0, unsigned *pX1, unsigned *pY1)
{
	while (__atomic_exchange_n (&m_nDirtyLock, 1, __ATOMIC_ACQUIRE))
	{
		// spin
	}

	bool bDirty = m_bDirty;
	if (bDirty)
	{
		*pX0 = m_nDirtyX0;
		*pY0 = m_nDirtyY0;
		*pX1 = m_nDirtyX1;
		*pY1 = m_nDirtyY1;
		m_bDirty = false;
	}

	__atomic_store_n (&m_nDirtyLock, 0, __ATOMIC_RELEASE);

	return bDirty;
}

uint16_t CILI9341Emulator::GetPixel (unsigned x, unsigned y) const
{
	if (   x >= GetWidth ()
	    || y >= GetHeight ())
	{
		return 0;
	}

	return m_Memory[MemoryIndex (x, y)];
}

void CILI9341Emulator::GetImage (uint16_t *pBuffer) const
{
	unsigned nWidth = GetWidth ();
	unsigned nHeight = GetHeight ();

	for (unsigned y = 0; y < nHeight; y++)
	{
		for (unsigned x = 0; x < nWidth; x++)
		{
			*pBuffer++ = m_Memory[MemoryIndex (x, y)];
		}
	}
}
