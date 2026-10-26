//
// circle/i2cmaster.h (Linux host build): the I2C bus of a virtual Zynthian
// V4 board (hostboard.cpp). Only its MCP23017 at 0x20 answers, with the
// encoder and switch inputs set by the window; other addresses do not
// acknowledge.
//
#ifndef _circle_i2cmaster_h
#define _circle_i2cmaster_h

#include <circle/types.h>

#define I2C_MASTER_ERROR_NACK	2

class CI2CMaster
{
public:
	CI2CMaster (unsigned nDevice, boolean bFastMode = FALSE, unsigned nConfig = 0) {}
	boolean Initialize (void)		{ return TRUE; }
	void SetClock (unsigned nClockSpeed)	{}

	int Read (u8 ucAddress, void *pBuffer, unsigned nCount);
	int Write (u8 ucAddress, const void *pBuffer, unsigned nCount);
	int WriteReadRepeatedStart (u8 ucAddress, const void *pWriteBuffer, unsigned nWriteCount,
				    void *pReadBuffer, unsigned nReadCount);
};

#endif
