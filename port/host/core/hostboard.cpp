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
static CHostBoardBus *s_pBus = nullptr;	// a real board's MCP23017

void host_board_set_bus (CHostBoardBus *pBus)
{
	s_pBus = pBus;
}

// the inputs held low by the window or the controls, over the read bytes
// from register ucRegister on
static void ApplyPressed (u8 ucRegister, u8 *pData, unsigned nCount)
{
	u16 usLow = __atomic_load_n (&s_usLowMask, __ATOMIC_ACQUIRE);
	for (unsigned i = 0; i < nCount; i++, ucRegister++)
	{
		if (ucRegister == GPIOA)
		{
			pData[i] &= ~(usLow & 0xFF);
		}
		else if (ucRegister == GPIOA + 1)
		{
			pData[i] &= ~(usLow >> 8);
		}
	}
}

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

	if (s_pBus)
	{
		int nResult = s_pBus->WriteRead (nullptr, 0, (u8 *) pBuffer, nCount);
		if (nResult > 0)
		{
			ApplyPressed (s_ucMCPRegister, (u8 *) pBuffer, nResult);
			s_ucMCPRegister += nResult;
		}

		return nResult;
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
		s_ucMCPRegister = *(const u8 *) pBuffer;	// virtual: register writes are ignored
	}

	if (s_pBus)
	{
		return s_pBus->Write ((const u8 *) pBuffer, nCount);
	}

	return nCount;
}

int CI2CMaster::WriteReadRepeatedStart (u8 ucAddress, const void *pWriteBuffer, unsigned nWriteCount,
					void *pReadBuffer, unsigned nReadCount)
{
	if (s_pBus && ucAddress == MCPAddress)
	{
		u8 ucRegister = nWriteCount > 0 ? *(const u8 *) pWriteBuffer : s_ucMCPRegister;
		int nResult = s_pBus->WriteRead ((const u8 *) pWriteBuffer, nWriteCount,
						 (u8 *) pReadBuffer, nReadCount);
		if (nResult > 0)
		{
			ApplyPressed (ucRegister, (u8 *) pReadBuffer, nResult);
			s_ucMCPRegister = ucRegister + nResult;
		}

		return nResult;
	}

	int nResult = Write (ucAddress, pWriteBuffer, nWriteCount);
	if (nResult < 0)
	{
		return nResult;
	}

	return Read (ucAddress, pReadBuffer, nReadCount);
}
