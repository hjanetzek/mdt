//
// hostboard.h
//
// The virtual Zynthian V4 board of the Linux host build: the MCP23017 inputs
// (encoders, switches) that CZynMCP23017 reads over CI2CMaster. With a real
// board (linux/zynboard.h: a Zynthian V4 kit under Linux) its MCP23017
// answers instead; the inputs held low here still press on top of it.
//
#ifndef _hostboard_h
#define _hostboard_h

#include <circle/types.h>

// MCP23017 input bits held low (pressed), see zynmcp.h for the bit numbers
void host_board_press (unsigned nBit, boolean bPressed);

// the MCP23017 of a real board: CI2CMaster's transfers to 0x20 go to it
class CHostBoardBus
{
public:
	virtual ~CHostBoardBus (void) {}

	// as CI2CMaster: the bytes transferred, < 0 on an error
	virtual int Write (const u8 *pBuffer, unsigned nCount) = 0;
	virtual int WriteRead (const u8 *pWrite, unsigned nWriteCount, u8 *pRead, unsigned nReadCount) = 0;
};

// before host_app_initialize(); nullptr: the virtual board
void host_board_set_bus (CHostBoardBus *pBus);

#endif
