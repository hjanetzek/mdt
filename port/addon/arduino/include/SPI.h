//
// SPI.h
//
// Arduino SPI API. MicroDexed-touch talks SPI only to its display and
// touch controller; on the Zynthian these are served by the board HAL
// (ILI9341_t3n draws into a frame buffer), so the SPI objects are inert:
// transfers return zeros.
//
#ifndef _arduino_SPI_h
#define _arduino_SPI_h

#include "Arduino.h"

#define SPI_MODE0		0x00
#define SPI_MODE1		0x04
#define SPI_MODE2		0x08
#define SPI_MODE3		0x0C

#define SPI_CLOCK_DIV2		0x04
#define SPI_CLOCK_DIV4		0x00
#define SPI_CLOCK_DIV8		0x05
#define SPI_CLOCK_DIV16		0x01
#define SPI_CLOCK_DIV32		0x06
#define SPI_CLOCK_DIV64		0x02
#define SPI_CLOCK_DIV128	0x03

#define SPI_HAS_TRANSACTION	1

class SPISettings
{
public:
	constexpr SPISettings (void) : m_nClock (4000000), m_nBitOrder (MSBFIRST), m_nMode (SPI_MODE0) {}
	constexpr SPISettings (uint32_t clock, uint8_t bitOrder, uint8_t dataMode)
	:	m_nClock (clock), m_nBitOrder (bitOrder), m_nMode (dataMode) {}

	uint32_t m_nClock;
	uint8_t m_nBitOrder;
	uint8_t m_nMode;
};

class SPIClass
{
public:
	void begin (void)					{}
	void end (void)						{}
	void beginTransaction (SPISettings settings)		{}
	void endTransaction (void)				{}
	void usingInterrupt (uint8_t n)				{}
	void notUsingInterrupt (uint8_t n)			{}

	uint8_t transfer (uint8_t data)				{ return 0; }
	uint16_t transfer16 (uint16_t data)			{ return 0; }
	uint32_t transfer32 (uint32_t data)			{ return 0; }
	void transfer (void *buf, size_t count)			{ memset (buf, 0, count); }
	void transfer (const void *txbuf, void *rxbuf, size_t count)
	{
		if (rxbuf)
		{
			memset (rxbuf, 0, count);
		}
	}

	void setBitOrder (uint8_t bitOrder)			{}
	void setDataMode (uint8_t dataMode)			{}
	void setClockDivider (uint8_t clockDiv)			{}
	void setMOSI (uint8_t pin)				{}
	void setMISO (uint8_t pin)				{}
	void setSCK (uint8_t pin)				{}
	void setCS (uint8_t pin)				{}
	bool pinIsChipSelect (uint8_t pin)			{ return false; }
};

extern SPIClass SPI;
extern SPIClass SPI1;
extern SPIClass SPI2;

#endif
