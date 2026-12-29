//
// zynmcp.h
//
// MCP23017 at 0x20 (ZynScreen/Zynaptik): the 4 encoders and 4 switches of
// the Zynthian V4, all inputs with pull-ups (active low). Bit n of Read()
// is "pin 100 + n" in HARDWARE.md (GPA0..7 = bits 0..7, GPB0..7 = 8..15).
//
#ifndef _zynmcp_h
#define _zynmcp_h

#include <circle/i2cmaster.h>
#include <circle/types.h>

class CZynMCP23017
{
public:
	static const u8 Address = 0x20;

	// encoder pins (bit numbers), from HARDWARE.md
	struct TEncoder { unsigned nA, nB, nSwitch; };
	static const TEncoder Encoders[4];
	static const unsigned Switches[4];		// S1..S4

	CZynMCP23017 (CI2CMaster *pI2C);

	// before Initialize(): interrupt-on-change on all 16 inputs (INTA for
	// GPA, INTB for GPB, active low, push-pull; cleared by Read()), for a
	// host that samples only after an INT edge (Linux: port/host/linux/zynboard.h);
	// default off: polled
	void SetInterruptOnChange (boolean bOn)	{ m_bInterrupts = bOn; }

	boolean Initialize (void);

	// all 16 inputs, TRUE on success (may be called from any core)
	boolean Read (u16 *pState);

private:
	boolean WriteRegister (u8 ucRegister, u8 ucValue);

private:
	CI2CMaster *m_pI2C;
	boolean m_bInterrupts;
};

#endif
