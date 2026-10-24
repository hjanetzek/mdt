//
// Wire.h
//
// Arduino TwoWire (I2C master) on Circle's CI2CMaster. Wire is I2C bus 1
// (GPIO2/3), which the Zynthian shares between the codecs, the MCP23017 and
// the Zynaptik board. endTransmission(false) followed by requestFrom()
// becomes one repeated start transfer.
//
#ifndef _arduino_Wire_h
#define _arduino_Wire_h

#include "Arduino.h"

#define BUFFER_LENGTH		136
#define WIRE_HAS_END		1

class CI2CMaster;

class TwoWire : public Stream
{
public:
	TwoWire (unsigned nBus);

	void begin (void);
	void begin (uint8_t address)		{ begin (); }	// no slave mode
	void end (void)				{}
	void setClock (uint32_t frequency);
	void setSDA (uint8_t pin)		{}
	void setSCL (uint8_t pin)		{}
	void setDefaultTimeout (uint32_t timeout) {}

	// Circle: use this (initialized) master instead of creating one, so that
	// the board code and the sketch share the bus safely (CI2CMaster locks)
	void setI2CMaster (CI2CMaster *pI2C)	{ m_pI2C = pI2C; }

	void beginTransmission (uint8_t address);
	void beginTransmission (int address)	{ beginTransmission ((uint8_t) address); }
	uint8_t endTransmission (uint8_t sendStop = 1);

	uint8_t requestFrom (uint8_t address, uint8_t quantity, uint8_t sendStop = 1);
	uint8_t requestFrom (int address, int quantity, int sendStop = 1)
	{
		return requestFrom ((uint8_t) address, (uint8_t) quantity, (uint8_t) sendStop);
	}

	size_t write (uint8_t data) override;
	size_t write (const uint8_t *data, size_t quantity) override;
	size_t write (unsigned long n)		{ return write ((uint8_t) n); }
	size_t write (long n)			{ return write ((uint8_t) n); }
	size_t write (unsigned int n)		{ return write ((uint8_t) n); }
	size_t write (int n)			{ return write ((uint8_t) n); }
	using Print::write;

	int available (void) override		{ return m_nRxLength - m_nRxIndex; }
	int read (void) override;
	int peek (void) override;
	void flush (void) override		{}

private:
	unsigned m_nBus;
	CI2CMaster *m_pI2C;

	uint8_t m_ucAddress;
	bool m_bTransmitting;
	bool m_bPending;			// endTransmission(false) done
	uint8_t m_TxBuffer[BUFFER_LENGTH];
	unsigned m_nTxLength;

	uint8_t m_RxBuffer[BUFFER_LENGTH];
	unsigned m_nRxLength;
	unsigned m_nRxIndex;
};

extern TwoWire Wire;

#endif
