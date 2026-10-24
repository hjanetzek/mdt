//
// zynscreen.h
//
// ZynScreen 3.5 (v1): ILI9486, 480 x 320 (landscape, as rotate=270 on
// Zynthian OS), on SPI0 CE0 behind a 16 bit shift register: every command
// and parameter byte is sent as a 16 bit word, pixels as RGB565 big endian.
// DC = GPIO24, RESET = GPIO25 (active low), backlight = GPIO22.
// See HARDWARE.md and dumps/piscreen2r-notouch.dts.
//
// The SPI master may be shared with the touch controller (CE1): CSPIMaster
// serializes single transfers, but not the clock setting, so the touch
// must be read on the same core as the display is written.
//
#ifndef _zynscreen_h
#define _zynscreen_h

#include <circle/spimaster.h>
#include <circle/gpiopin.h>
#include <circle/types.h>

class CZynScreen
{
public:
	static const unsigned Width = 480;
	static const unsigned Height = 320;
	static const unsigned ChipSelect = 0;
	static const unsigned ClockHz = 62500000;	// overlay: 64 MHz (core clock / 8)

	CZynScreen (CSPIMaster *pSPI);
	~CZynScreen (void);

	boolean Initialize (void);

	void SetBacklight (boolean bOn);

	// fill a rectangle (inclusive coordinates) with one RGB565 color
	void Fill (unsigned x0, unsigned y0, unsigned x1, unsigned y1, u16 usColor);

	// begin writing pixels into the window (inclusive coordinates), row by
	// row; then call WritePixels() until the window is full
	void SetWindow (unsigned x0, unsigned y0, unsigned x1, unsigned y1);
	void WritePixels (const u16 *pPixels, unsigned nCount);	// RGB565, host order

private:
	void Command (u8 ucCommand, const u8 *pParams = 0, unsigned nParams = 0);
	void Write (const void *pData, unsigned nLength);

private:
	CSPIMaster *m_pSPI;

	CGPIOPin m_DCPin;
	CGPIOPin m_ResetPin;
	CGPIOPin m_BacklightPin;

	static const unsigned BufferPixels = 8192;
	u16 m_Buffer[BufferPixels];		// big endian pixels for SPI
};

#endif
