//
// zyntouch.h
//
// ADS7846 resistive touch controller of the ZynScreen: SPI0 CE1 at 2 MHz,
// PENIRQ = GPIO17 (low while touched). Delivers raw 12 bit values; the
// mapping to the panel is calibration (see the application).
//
// Shares the SPI master with the display: call from the core that writes
// the display (the SPI clock is set per transfer).
//
#ifndef _zyntouch_h
#define _zyntouch_h

#include <circle/spimaster.h>
#include <circle/gpiopin.h>
#include <circle/types.h>

class CZynTouch
{
public:
	static const unsigned ChipSelect = 1;
	static const unsigned ClockHz = 2000000;

	CZynTouch (CSPIMaster *pSPI, unsigned nRestoreClockHz);

	// TRUE if touched; raw ADC values: X channel (0xD0), Y channel (0x90),
	// pressure (Z1 + 4095 - Z2, larger is firmer)
	boolean Read (unsigned *pX, unsigned *pY, unsigned *pZ);

private:
	unsigned Measure (u8 ucCommand);

private:
	CSPIMaster *m_pSPI;
	unsigned m_nRestoreClockHz;		// the display's clock
	CGPIOPin m_PenIRQPin;
};

#endif
