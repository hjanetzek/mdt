//
// ili9341emu.cpp
//
// ILI9341 controller emulation at native resolution, see ili9341emu.h.
//
#include "ili9341emu.h"
#include "nativefont.h"
#include <string.h>
#include <math.h>

CILI9341Emulator *CILI9341Emulator::s_pThis = nullptr;

static CILI9341Emulator s_Emulator;	// the one display of MicroDexed-touch

CILI9341Emulator::CILI9341Emulator (void)
:	m_ucCommand (0),
	m_nDataBytes (0),
	m_nStartColumn (0),
	m_nEndColumn (319),
	m_nStartPage (0),
	m_nEndPage (239),
	m_nColumn (0),
	m_nPage (0),
	m_bMV (true),			// MicroDexed-touch runs in landscape
	m_bInverted (false),
	m_bDisplayOn (false),
	m_ucBrightness (0xFF),
	m_nGeneration (0),
	m_bWindowWritten (false),
	m_nDirtyLock (0),
	m_bDirty (false),
	m_nDirtyX0 (0), m_nDirtyY0 (0), m_nDirtyX1 (0), m_nDirtyY1 (0)
{
	memset (m_Canvas, 0, sizeof m_Canvas);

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
		// MX/MY only mirror the physical panel memory, which is not
		// modelled: the sketch's coordinates are what it wants to see
		if (m_bMV != !!(ucData & 0x20))
		{
			m_bMV = !!(ucData & 0x20);
			MarkAllDirty ();
		}
		break;

	case VMCTR2:
		m_ucBrightness = ucData;
		break;

	default:
		break;
	}
}

void CILI9341Emulator::WritePixel (uint16_t usColor)
{
	if (   m_nColumn < GetWidth ()
	    && m_nPage < GetHeight ())
	{
		FillNative (NativeX (m_nColumn), NativeY (m_nPage),
			    NativeX (m_nColumn + 1), NativeY (m_nPage + 1), usColor);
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

void CILI9341Emulator::FillNative (int x0, int y0, int x1, int y1, uint16_t usColor)
{
	for (int y = y0; y < y1; y++)
	{
		uint16_t *p = m_Canvas + y * NativeWidth + x0;
		for (int x = x0; x < x1; x++)
		{
			*p++ = usColor;
		}
	}
}

bool CILI9341Emulator::DrawChar (int x, int y, unsigned char c, uint16_t usFG, uint16_t usBG,
				 unsigned nSizeX, unsigned nSizeY,
				 int nClipX1, int nClipY1, int nClipX2, int nClipY2)
{
	const TNativeFont *pFont;
	if (nSizeX == 1 && nSizeY == 1)
	{
		pFont = &NativeFont1;
	}
	else if (nSizeX == 2 && nSizeY == 2)
	{
		pFont = &NativeFont2;
	}
	else
	{
		return false;
	}

	const uint32_t *pGlyph = pFont->Glyph (c);
	if (!pGlyph)
	{
		return false;
	}

	// the cell in logical and native coordinates, clipped
	int lx1 = x + 6 * (int) nSizeX, ly1 = y + 8 * (int) nSizeY;	// exclusive
	int cx0 = x > nClipX1 ? x : nClipX1;
	int cy0 = y > nClipY1 ? y : nClipY1;
	int cx1 = lx1 < nClipX2 ? lx1 : nClipX2;
	int cy1 = ly1 < nClipY2 ? ly1 : nClipY2;
	if (cx0 >= cx1 || cy0 >= cy1)
	{
		return true;		// nothing visible
	}

	int nx0 = NativeX (x), ny0 = NativeY (y);		// glyph origin
	int ncx0 = NativeX (cx0), ncy0 = NativeY (cy0);		// visible part
	int ncx1 = NativeX (cx1), ncy1 = NativeY (cy1);
	if (ncx0 < 0) ncx0 = 0;
	if (ncy0 < 0) ncy0 = 0;
	if (ncx1 > (int) NativeWidth) ncx1 = NativeWidth;
	if (ncy1 > (int) NativeHeight) ncy1 = NativeHeight;

	bool bOpaque = usFG != usBG;
	for (int ny = ncy0; ny < ncy1; ny++)
	{
		int nRow = ny - ny0;
		uint32_t nBits = nRow < pFont->nHeight ? pGlyph[nRow] : 0;
		uint16_t *p = m_Canvas + ny * NativeWidth + ncx0;
		for (int nx = ncx0; nx < ncx1; nx++, p++)
		{
			int nCol = nx - nx0;
			bool bSet = nCol < pFont->nWidth && (nBits >> (pFont->nWidth - 1 - nCol)) & 1;
			if (bSet)
			{
				*p = usFG;
			}
			else if (bOpaque)
			{
				*p = usBG;
			}
		}
	}

	MarkDirty (cx0, cy0, cx1 - 1, cy1 - 1);
	m_nGeneration++;

	return true;
}

void CILI9341Emulator::NativeClip (int nClipX1, int nClipY1, int nClipX2, int nClipY2,
				   int *pX0, int *pY0, int *pX1, int *pY1) const
{
	*pX0 = NativeX (nClipX1 > 0 ? nClipX1 : 0);
	*pY0 = NativeY (nClipY1 > 0 ? nClipY1 : 0);
	*pX1 = NativeX (nClipX2 < (int) GetWidth () ? nClipX2 : GetWidth ());
	*pY1 = NativeY (nClipY2 < (int) GetHeight () ? nClipY2 : GetHeight ());
}

void CILI9341Emulator::DrawLine (int x0, int y0, int x1, int y1, uint16_t usColor,
				 int nClipX1, int nClipY1, int nClipX2, int nClipY2)
{
	int cx0, cy0, cx1, cy1;
	NativeClip (nClipX1, nClipY1, nClipX2, nClipY2, &cx0, &cy0, &cx1, &cy1);

	// from the centre of the first logical pixel's block to the last's
	int nx0 = (NativeX (x0) + NativeX (x0 + 1)) / 2, ny0 = (NativeY (y0) + NativeY (y0 + 1)) / 2;
	int nx1 = (NativeX (x1) + NativeX (x1 + 1)) / 2, ny1 = (NativeY (y1) + NativeY (y1 + 1)) / 2;

	int dx = nx1 > nx0 ? nx1 - nx0 : nx0 - nx1, sx = nx0 < nx1 ? 1 : -1;
	int dy = ny1 > ny0 ? ny0 - ny1 : ny1 - ny0, sy = ny0 < ny1 ? 1 : -1;	// dy <= 0
	int err = dx + dy;
	while (true)
	{
		if (nx0 >= cx0 && nx0 < cx1 && ny0 >= cy0 && ny0 < cy1)
		{
			m_Canvas[ny0 * NativeWidth + nx0] = usColor;
		}

		if (nx0 == nx1 && ny0 == ny1)
		{
			break;
		}

		int e2 = 2 * err;
		if (e2 >= dy) { err += dy; nx0 += sx; }
		if (e2 <= dx) { err += dx; ny0 += sy; }
	}

	MarkDirty (x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, x0 > x1 ? x0 : x1, y0 > y1 ? y0 : y1);
	m_nGeneration++;
}

void CILI9341Emulator::WriteNative (int nx, int ny, const uint16_t *pPixels, unsigned nCount,
				    int nClipX1, int nClipY1, int nClipX2, int nClipY2)
{
	int cx0, cy0, cx1, cy1;
	NativeClip (nClipX1, nClipY1, nClipX2, nClipY2, &cx0, &cy0, &cx1, &cy1);
	if (ny < cy0 || ny >= cy1)
	{
		return;
	}

	int x0 = nx, x1 = nx + (int) nCount;		// exclusive
	if (x0 < cx0) x0 = cx0;
	if (x1 > cx1) x1 = cx1;
	if (x0 >= x1)
	{
		return;
	}

	uint16_t *p = m_Canvas + ny * NativeWidth + x0;
	for (int x = x0; x < x1; x++)
	{
		*p++ = pPixels[x - nx];
	}

	// the logical pixels touched
	MarkDirty (FloorDiv (x0 * (int) GetWidth (), (int) NativeWidth),
		   FloorDiv (ny * (int) GetHeight (), (int) NativeHeight),
		   FloorDiv ((x1 - 1) * (int) GetWidth (), (int) NativeWidth),
		   FloorDiv (ny * (int) GetHeight (), (int) NativeHeight));
	m_nGeneration++;
}

void CILI9341Emulator::DrawCircle (int x0, int y0, int r, uint16_t usColor, bool bFill,
				   int nClipX1, int nClipY1, int nClipX2, int nClipY2)
{
	if (r < 0)
	{
		return;
	}

	int cx0, cy0, cx1, cy1;
	NativeClip (nClipX1, nClipY1, nClipX2, nClipY2, &cx0, &cy0, &cx1, &cy1);

	// centre (may be on a pixel edge) and radius in native pixels; a
	// logical circle covers the pixels up to r + 0.5 from its centre
	float fCX = (NativeX (x0) + NativeX (x0 + 1)) / 2.0f;
	float fCY = (NativeY (y0) + NativeY (y0 + 1)) / 2.0f;
	float fScale = (float) NativeHeight / GetHeight ();
	if ((float) NativeWidth / GetWidth () < fScale)
	{
		fScale = (float) NativeWidth / GetWidth ();
	}
	float fOuter = (r + 0.5f) * fScale;
	float fInner = fOuter - 1.25f;		// outline: about 1 native pixel
	float fOuter2 = fOuter * fOuter;
	float fInner2 = fInner > 0.0f ? fInner * fInner : -1.0f;

	int ny0 = (int) floorf (fCY - fOuter), ny1 = (int) ceilf (fCY + fOuter);
	int nx0 = (int) floorf (fCX - fOuter), nx1 = (int) ceilf (fCX + fOuter);
	if (ny0 < cy0) ny0 = cy0;
	if (nx0 < cx0) nx0 = cx0;
	if (ny1 > cy1) ny1 = cy1;
	if (nx1 > cx1) nx1 = cx1;

	for (int ny = ny0; ny < ny1; ny++)
	{
		float fDY = ny + 0.5f - fCY;
		for (int nx = nx0; nx < nx1; nx++)
		{
			float fDX = nx + 0.5f - fCX;
			float fD2 = fDX * fDX + fDY * fDY;
			if (fD2 <= fOuter2 && (bFill || fD2 > fInner2))
			{
				m_Canvas[ny * NativeWidth + nx] = usColor;
			}
		}
	}

	int lx0 = x0 - r < 0 ? 0 : x0 - r, ly0 = y0 - r < 0 ? 0 : y0 - r;
	int lx1 = x0 + r >= (int) GetWidth () ? GetWidth () - 1 : x0 + r;
	int ly1 = y0 + r >= (int) GetHeight () ? GetHeight () - 1 : y0 + r;
	if (lx0 <= lx1 && ly0 <= ly1)
	{
		MarkDirty (lx0, ly0, lx1, ly1);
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

	MarkDirty (m_nStartColumn, m_nStartPage,
		   m_nEndColumn < nWidth ? m_nEndColumn : nWidth - 1,
		   m_nEndPage < nHeight ? m_nEndPage : nHeight - 1);
}

void CILI9341Emulator::MarkDirty (int x0, int y0, int x1, int y1)
{
	while (__atomic_exchange_n (&m_nDirtyLock, 1, __ATOMIC_ACQUIRE))
	{
		// spin
	}

	if (!m_bDirty)
	{
		m_nDirtyX0 = x0;
		m_nDirtyY0 = y0;
		m_nDirtyX1 = x1;
		m_nDirtyY1 = y1;
		m_bDirty = true;
	}
	else
	{
		if ((unsigned) x0 < m_nDirtyX0) m_nDirtyX0 = x0;
		if ((unsigned) y0 < m_nDirtyY0) m_nDirtyY0 = y0;
		if ((unsigned) x1 > m_nDirtyX1) m_nDirtyX1 = x1;
		if ((unsigned) y1 > m_nDirtyY1) m_nDirtyY1 = y1;
	}

	__atomic_store_n (&m_nDirtyLock, 0, __ATOMIC_RELEASE);
}

void CILI9341Emulator::MarkAllDirty (void)
{
	MarkDirty (0, 0, GetWidth () - 1, GetHeight () - 1);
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
