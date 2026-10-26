//
// hostboard.h
//
// The virtual Zynthian V4 board of the Linux host build: the MCP23017 inputs
// (encoders, switches) that CZynMCP23017 reads over CI2CMaster.
//
#ifndef _hostboard_h
#define _hostboard_h

#include <circle/types.h>

// MCP23017 input bits held low (pressed), see zynmcp.h for the bit numbers
void host_board_press (unsigned nBit, boolean bPressed);

#endif
