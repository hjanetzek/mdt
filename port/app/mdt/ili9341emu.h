//
// ili9341emu.h
//
// Emulation of the ILI9341 display controller MicroDexed-touch draws on,
// rendering at the panel's native resolution:
//  - the sketch draws in its logical 320 x 240 (the controller's address
//    window, in the sketch's rotation)
//  - every logical pixel becomes a block of the native canvas (480 x 320,
//    x * 3/2, y * 4/3), so filled areas tile exactly
//  - text is drawn natively with real fonts (DrawChar(), called from
//    ILI9341_t3n::drawChar())
//
// Supported commands: CASET, PASET, RAMWR, RAMWRC (0x3C), MADCTL (MV only:
// the sketch's coordinates are used as they are), INVON/INVOFF,
// DISPON/DISPOFF, VMCTR2 (brightness); everything else is ignored.
//
#ifndef _ili9341emu_h
#define _ili9341emu_h

#include <stdint.h>

class CILI9341Emulator
{
public:
	static const unsigned NativeWidth = 480;	// the canvas (ZynScreen)
	static const unsigned NativeHeight = 320;

	CILI9341Emulator (void);

	void Command (uint8_t ucCommand);
	void Data8 (uint8_t ucData);
	void Data16 (uint16_t usData)
	{
		if (m_ucCommand == RAMWR && m_nDataBytes == 0)
		{
			WritePixel (usData);	// fast path
		}
		else
		{
			Data8 (usData >> 8);
			Data8 (usData & 0xFF);
		}
	}

	// a text character in the cell at logical (x, y), 6 * nSizeX by
	// 8 * nSizeY logical pixels, clipped to the logical rectangle
	// [nClipX1, nClipX2) x [nClipY1, nClipY2); usBG == usFG: transparent.
	// FALSE if there is no native glyph (the caller draws it as before).
	bool DrawChar (int x, int y, unsigned char c, uint16_t usFG, uint16_t usBG,
		       unsigned nSizeX, unsigned nSizeY,
		       int nClipX1, int nClipY1, int nClipX2, int nClipY2);

	// a line between the logical pixels (x0, y0) and (x1, y1), 1 native
	// pixel wide, clipped like DrawChar(); for diagonal lines (axis aligned
	// lines stay blocks, the sketch builds filled shapes from them)
	void DrawLine (int x0, int y0, int x1, int y1, uint16_t usColor,
		       int nClipX1, int nClipY1, int nClipX2, int nClipY2);

	// circles around the logical pixel (x0, y0), radius r logical pixels,
	// drawn round at native resolution (radius scaled by the smaller factor)
	void DrawCircle (int x0, int y0, int r, uint16_t usColor, bool bFill,
			 int nClipX1, int nClipY1, int nClipX2, int nClipY2);

	// nCount native pixels (RGB565) from the native pixel (nx, ny) on, clipped
	// like DrawChar() (logical clip rectangle); for gauges the sketch renders
	// at native resolution itself (new_ui.h, NI_NATIVE)
	void WriteNative (int nx, int ny, const uint16_t *pPixels, unsigned nCount,
			  int nClipX1, int nClipY1, int nClipX2, int nClipY2);

	// the sketch's logical size (current rotation)
	unsigned GetWidth (void) const		{ return m_bMV ? 320 : 240; }
	unsigned GetHeight (void) const		{ return m_bMV ? 240 : 320; }

	// logical to native coordinates (left/top edge of a logical pixel)
	int NativeX (int x) const		{ return FloorDiv (x * (int) NativeWidth, (int) GetWidth ()); }
	int NativeY (int y) const		{ return FloorDiv (y * (int) NativeHeight, (int) GetHeight ()); }

	// the native canvas, RGB565
	const uint16_t *GetNativeRow (unsigned y) const	{ return m_Canvas + y * NativeWidth; }

	// incremented with every change, to detect changes
	unsigned GetGeneration (void) const	{ return m_nGeneration; }

	// the area changed since the last call (logical coordinates, inclusive),
	// false if nothing changed; may be called from another core
	bool GetDirtyRect (unsigned *pX0, unsigned *pY0, unsigned *pX1, unsigned *pY1);

	bool IsDisplayOn (void) const		{ return m_bDisplayOn; }
	bool IsInverted (void) const		{ return m_bInverted; }
	uint8_t GetBrightness (void) const	{ return m_ucBrightness; }

	static CILI9341Emulator *Get (void);

private:
	enum
	{
		CASET = 0x2A,
		PASET = 0x2B,
		RAMWR = 0x2C,
		RAMWRC = 0x3C,
		MADCTL = 0x36,
		INVOFF = 0x20,
		INVON = 0x21,
		DISPOFF = 0x28,
		DISPON = 0x29,
		VMCTR2 = 0xC7
	};

	static int FloorDiv (int a, int b)	{ return a >= 0 ? a / b : -((-a + b - 1) / b); }

	void WritePixel (uint16_t usColor);
	void FillNative (int x0, int y0, int x1, int y1, uint16_t usColor);	// exclusive
	void NativeClip (int nClipX1, int nClipY1, int nClipX2, int nClipY2,
			 int *pX0, int *pY0, int *pX1, int *pY1) const;	// exclusive
	void MarkDirty (int x0, int y0, int x1, int y1);	// logical, inclusive
	void MarkWindowDirty (void);		// the current address window
	void MarkAllDirty (void);

private:
	uint16_t m_Canvas[NativeWidth * NativeHeight];

	uint8_t m_ucCommand;
	unsigned m_nDataBytes;		// of the current command
	uint8_t m_Data[4];

	// address window (logical) and write pointer
	unsigned m_nStartColumn, m_nEndColumn;
	unsigned m_nStartPage, m_nEndPage;
	unsigned m_nColumn, m_nPage;

	bool m_bMV;
	bool m_bInverted;
	bool m_bDisplayOn;
	uint8_t m_ucBrightness;

	volatile unsigned m_nGeneration;

	bool m_bWindowWritten;			// pixels written, window not yet marked
	volatile int m_nDirtyLock;
	bool m_bDirty;
	unsigned m_nDirtyX0, m_nDirtyY0, m_nDirtyX1, m_nDirtyY1;

	static CILI9341Emulator *s_pThis;
};

#endif
