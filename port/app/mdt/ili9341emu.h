//
// ili9341emu.h
//
// Emulation of the ILI9341 display controller MicroDexed-touch draws on.
// ILI9341_t3n sends its commands and data here instead of to LPSPI; the
// controller's frame memory (240 x 320, RGB565) is kept in RAM, from where
// the board shows it (or a screenshot is taken).
//
// Supported: CASET, PASET, RAMWR, RAMWRC (0x3C), MADCTL (MX, MY, MV),
// INVON/INVOFF, DISPON/DISPOFF, VMCTR2 (brightness); everything else is
// accepted and ignored.
//
#ifndef _ili9341emu_h
#define _ili9341emu_h

#include <stdint.h>

class CILI9341Emulator
{
public:
	static const unsigned Columns = 240;	// physical frame memory
	static const unsigned Rows = 320;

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

	// the image as the sketch sees it (current rotation): width x height
	// pixels, RGB565, row by row
	unsigned GetWidth (void) const		{ return m_bMV ? Rows : Columns; }
	unsigned GetHeight (void) const		{ return m_bMV ? Columns : Rows; }
	uint16_t GetPixel (unsigned x, unsigned y) const;
	void GetImage (uint16_t *pBuffer) const;	// GetWidth () * GetHeight ()

	// incremented with every pixel write, to detect changes
	unsigned GetGeneration (void) const	{ return m_nGeneration; }

	// the area changed since the last call (sketch coordinates, inclusive),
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

	void WritePixel (uint16_t usColor);
	void MarkWindowDirty (void);		// the current address window
	void MarkAllDirty (void);
	unsigned MemoryIndex (unsigned nColumn, unsigned nPage) const;

private:
	uint16_t m_Memory[Columns * Rows];

	uint8_t m_ucCommand;
	unsigned m_nDataBytes;		// of the current command
	uint8_t m_Data[4];

	// address window (column/page in MCU coordinates) and write pointer
	unsigned m_nStartColumn, m_nEndColumn;
	unsigned m_nStartPage, m_nEndPage;
	unsigned m_nColumn, m_nPage;

	bool m_bMX, m_bMY, m_bMV;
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
