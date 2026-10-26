//
// circle/i2cmaster.h (Linux host build): no I2C bus, Initialize() fails and
// Wire reports every transfer as not acknowledged
//
#ifndef _circle_i2cmaster_h
#define _circle_i2cmaster_h

#include <circle/types.h>

#define I2C_MASTER_ERROR_NACK	2

class CI2CMaster
{
public:
	CI2CMaster (unsigned nDevice, boolean bFastMode = FALSE, unsigned nConfig = 0) {}
	boolean Initialize (void)				{ return FALSE; }
	void SetClock (unsigned nClockSpeed)			{}
	int Read (u8 ucAddress, void *pBuffer, unsigned nCount)	{ return -I2C_MASTER_ERROR_NACK; }
	int Write (u8 ucAddress, const void *pBuffer, unsigned nCount) { return -I2C_MASTER_ERROR_NACK; }
	int WriteReadRepeatedStart (u8 ucAddress, const void *pWriteBuffer, unsigned nWriteCount,
				    void *pReadBuffer, unsigned nReadCount)	{ return -I2C_MASTER_ERROR_NACK; }
};

#endif
