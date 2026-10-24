//
// zynscreen.cpp
//
#include "zynscreen.h"
#include <circle/timer.h>
#include <circle/logger.h>
#include <assert.h>

static const char From[] = "zynscreen";

enum
{
	GPIODC = 24,
	GPIOReset = 25,
	GPIOBacklight = 22
};

// Zynthian OS overlay piscreen2r: { command, number of parameters, parameters }
static const u8 InitSequence[] =
{
	0xB0, 1, 0x00,			// interface mode control
	0x11, 0,			// sleep out (then 255 ms)
	0x3A, 1, 0x55,			// 16 bit pixels
	0xC0, 2, 0x11, 0x09,		// power control 1
	0xC1, 1, 0x41,			// power control 2
	0xC5, 4, 0x00, 0x00, 0x00, 0x00, // VCOM control
	0xB6, 2, 0x00, 0x02,		// display function control
	0xF7, 4, 0xA9, 0x51, 0x2C, 0x02, // adjust control 3
	0xBE, 2, 0x00, 0x04,
	0xE9, 1, 0x00,
	0x36, 1, 0xE8,			// MADCTL: MY MX MV BGR (rotate 270, landscape)
	0
};

CZynScreen::CZynScreen (CSPIMaster *pSPI)
:	m_pSPI (pSPI),
	m_DCPin (GPIODC, GPIOModeOutput),
	m_ResetPin (GPIOReset, GPIOModeOutput),
	m_BacklightPin (GPIOBacklight, GPIOModeOutput)
{
	m_BacklightPin.Write (LOW);
	m_ResetPin.Write (HIGH);
}

CZynScreen::~CZynScreen (void)
{
}

boolean CZynScreen::Initialize (void)
{
	m_pSPI->SetClock (ClockHz);
	m_pSPI->SetMode (0, 0);

	m_ResetPin.Write (LOW);
	CTimer::SimpleMsDelay (20);
	m_ResetPin.Write (HIGH);
	CTimer::SimpleMsDelay (120);

	for (const u8 *p = InitSequence; *p; )
	{
		u8 ucCommand = *p++;
		unsigned nParams = *p++;
		Command (ucCommand, p, nParams);
		p += nParams;

		if (ucCommand == 0x11)
		{
			CTimer::SimpleMsDelay (255);
		}
	}

	Command (0x11);			// sleep out (as in the overlay)
	CTimer::SimpleMsDelay (5);
	Command (0x29);			// display on

	Fill (0, 0, Width - 1, Height - 1, 0x0000);
	SetBacklight (TRUE);

	CLogger::Get ()->Write (From, LogNotice, "%ux%u ILI9486 ready", Width, Height);

	return TRUE;
}

void CZynScreen::SetBacklight (boolean bOn)
{
	m_BacklightPin.Write (bOn ? HIGH : LOW);
}

void CZynScreen::Fill (unsigned x0, unsigned y0, unsigned x1, unsigned y1, u16 usColor)
{
	SetWindow (x0, y0, x1, y1);

	unsigned nCount = (x1 - x0 + 1) * (y1 - y0 + 1);
	u16 usBE = usColor >> 8 | usColor << 8;
	for (unsigned i = 0; i < BufferPixels; i++)
	{
		m_Buffer[i] = usBE;
	}

	while (nCount > 0)
	{
		unsigned nChunk = nCount < BufferPixels ? nCount : BufferPixels;
		Write (m_Buffer, nChunk * 2);
		nCount -= nChunk;
	}
}

void CZynScreen::SetWindow (unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
	assert (x0 <= x1 && x1 < Width && y0 <= y1 && y1 < Height);

	u8 Columns[] = { (u8) (x0 >> 8), (u8) x0, (u8) (x1 >> 8), (u8) x1 };
	u8 Pages[] = { (u8) (y0 >> 8), (u8) y0, (u8) (y1 >> 8), (u8) y1 };

	Command (0x2A, Columns, 4);	// CASET
	Command (0x2B, Pages, 4);	// PASET
	Command (0x2C);			// RAMWR, DC stays high for the pixels
}

void CZynScreen::WritePixels (const u16 *pPixels, unsigned nCount)
{
	while (nCount > 0)
	{
		unsigned nChunk = nCount < BufferPixels ? nCount : BufferPixels;
		for (unsigned i = 0; i < nChunk; i++)
		{
			u16 us = *pPixels++;
			m_Buffer[i] = us >> 8 | us << 8;
		}

		Write (m_Buffer, nChunk * 2);
		nCount -= nChunk;
	}
}

// every byte is sent as a 16 bit word (regwidth 16)
void CZynScreen::Command (u8 ucCommand, const u8 *pParams, unsigned nParams)
{
	u8 Word[2] = { 0x00, ucCommand };

	m_DCPin.Write (LOW);
	Write (Word, 2);

	m_DCPin.Write (HIGH);
	for (unsigned i = 0; i < nParams; i++)
	{
		Word[1] = pParams[i];
		Write (Word, 2);
	}
}

void CZynScreen::Write (const void *pData, unsigned nLength)
{
	int nResult = m_pSPI->Write (ChipSelect, pData, nLength);
	if (nResult != (int) nLength)
	{
		CLogger::Get ()->Write (From, LogWarning, "SPI write failed (%d)", nResult);
	}
}
