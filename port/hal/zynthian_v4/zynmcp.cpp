//
// zynmcp.cpp
//
#include "zynmcp.h"
#include <circle/logger.h>

static const char From[] = "zynmcp";

// register addresses with IOCON.BANK = 0
enum
{
	IODIRA = 0x00, IODIRB = 0x01,
	IPOLA = 0x02, IPOLB = 0x03,
	GPINTENA = 0x04, GPINTENB = 0x05,
	INTCONA = 0x08, INTCONB = 0x09,
	IOCON = 0x0A,
	GPPUA = 0x0C, GPPUB = 0x0D,
	GPIOA = 0x12
};

const CZynMCP23017::TEncoder CZynMCP23017::Encoders[4] =
{
	{ 2, 1, 0 },		// 1: A 102, B 101, switch 100
	{ 5, 4, 3 },		// 2: A 105, B 104, switch 103
	{ 10, 9, 8 },		// 3: A 110, B 109, switch 108
	{ 13, 12, 11 }		// 4: A 113, B 112, switch 111
};

const unsigned CZynMCP23017::Switches[4] = { 6, 7, 14, 15 };	// S1..S4: 106, 107, 114, 115

CZynMCP23017::CZynMCP23017 (CI2CMaster *pI2C)
:	m_pI2C (pI2C),
	m_bInterrupts (FALSE)
{
}

boolean CZynMCP23017::Initialize (void)
{
	// sequential addressing, INTA/INTB active low push-pull, unmirrored;
	// interrupts on change (against the last value) only if asked for, else
	// polled. Zynthian OS may have left IOCON = 0x22 (BANK 0), the reset
	// default is BANK 0 too
	const u8 ucIntEnable = m_bInterrupts ? 0xFF : 0x00;
	if (   !WriteRegister (IOCON, 0x00)
	    || !WriteRegister (IODIRA, 0xFF) || !WriteRegister (IODIRB, 0xFF)
	    || !WriteRegister (IPOLA, 0x00) || !WriteRegister (IPOLB, 0x00)
	    || !WriteRegister (GPPUA, 0xFF) || !WriteRegister (GPPUB, 0xFF)
	    || !WriteRegister (INTCONA, 0x00) || !WriteRegister (INTCONB, 0x00)
	    || !WriteRegister (GPINTENA, ucIntEnable) || !WriteRegister (GPINTENB, ucIntEnable))
	{
		CLogger::Get ()->Write (From, LogError, "MCP23017 at 0x%02X not responding", Address);

		return FALSE;
	}

	u16 usState = 0;
	Read (&usState);
	CLogger::Get ()->Write (From, LogNotice, "MCP23017 at 0x%02X ready, inputs 0x%04X%s",
				Address, usState, m_bInterrupts ? ", interrupt on change" : "");

	return TRUE;
}

boolean CZynMCP23017::Read (u16 *pState)
{
	u8 ucRegister = GPIOA;
	u8 Data[2];
	if (m_pI2C->WriteReadRepeatedStart (Address, &ucRegister, 1, Data, 2) != 2)
	{
		return FALSE;
	}

	*pState = Data[0] | Data[1] << 8;

	return TRUE;
}

boolean CZynMCP23017::WriteRegister (u8 ucRegister, u8 ucValue)
{
	u8 Data[2] = { ucRegister, ucValue };

	return m_pI2C->Write (Address, Data, 2) == 2;
}
