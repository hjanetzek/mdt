//
// hostboard.cpp
//
#include "hostboard.h"
#include <circle/i2cmaster.h>
#include <string.h>

static const u8 MCPAddress = 0x20;
static const u8 GPIOA = 0x12;

static volatile u16 s_usLowMask = 0;	// pressed inputs
static u8 s_ucMCPRegister = 0;

void host_board_press (unsigned nBit, boolean bPressed)
{
	if (bPressed)
	{
		__atomic_or_fetch (&s_usLowMask, 1 << nBit, __ATOMIC_RELEASE);
	}
	else
	{
		__atomic_and_fetch (&s_usLowMask, ~(1 << nBit), __ATOMIC_RELEASE);
	}
}

int CI2CMaster::Read (u8 ucAddress, void *pBuffer, unsigned nCount)
{
	if (ucAddress != MCPAddress)
	{
		return -I2C_MASTER_ERROR_NACK;
	}

	// sequential reads from the register pointer; only GPIOA/B matter
	u16 usInputs = ~__atomic_load_n (&s_usLowMask, __ATOMIC_ACQUIRE);
	u8 *pData = (u8 *) pBuffer;
	for (unsigned i = 0; i < nCount; i++, s_ucMCPRegister++)
	{
		pData[i] =   s_ucMCPRegister == GPIOA ? usInputs & 0xFF
			   : s_ucMCPRegister == GPIOA + 1 ? usInputs >> 8 : 0;
	}

	return nCount;
}

int CI2CMaster::Write (u8 ucAddress, const void *pBuffer, unsigned nCount)
{
	if (ucAddress != MCPAddress)
	{
		return -I2C_MASTER_ERROR_NACK;
	}

	if (nCount > 0)
	{
		s_ucMCPRegister = *(const u8 *) pBuffer;	// register writes are ignored
	}

	return nCount;
}

int CI2CMaster::WriteReadRepeatedStart (u8 ucAddress, const void *pWriteBuffer, unsigned nWriteCount,
					void *pReadBuffer, unsigned nReadCount)
{
	int nResult = Write (ucAddress, pWriteBuffer, nWriteCount);
	if (nResult < 0)
	{
		return nResult;
	}

	return Read (ucAddress, pReadBuffer, nReadCount);
}
