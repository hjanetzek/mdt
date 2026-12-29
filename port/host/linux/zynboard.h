//
// zynboard.h
//
// A Zynthian V4 kit's encoders and switches under Linux: its MCP23017
// (ZynScreen / Zynaptik layout, port/hal/zynthian_v4/HARDWARE.md) over
// i2c-dev, read by CZynMCP23017 and CMDTInput as on the Circle build
// (core/hostboard.h), so MDT sees the same encoders and buttons: encoder 2
// is its left encoder, encoder 4 its right one, S1..S4 its shortcuts.
//
// CMDTInput samples the inputs every millisecond. With libgpiod (MDT_GPIOD)
// the MCP23017 interrupts on change, and a sample is an I2C transfer only
// after an edge on INTA/INTB (GPIO 27 and 4) and for a while after it, else
// the last inputs, with a transfer every RefreshMs in any case (an edge
// missed); without libgpiod, or with "int=none", every sample is a transfer.
//
//   --input zynthian[:OPTION,...]
//     i2c=/dev/i2c-1    the I2C bus
//     addr=0x20         the MCP23017's address
//     chip=DEVICE       the GPIO chip of INTA/INTB (default: the SoC's,
//                       pinctrl-bcm2711/2835, else /dev/gpiochip0)
//     int=27:4          the INTA:INTB GPIO lines; int=none: polled
//
#ifndef _zynboard_h
#define _zynboard_h

#include "hostboard.h"
#include <atomic>
#include <string>

class CZynMCP23017;

class CZynBoard : public CHostBoardBus
{
public:
	CZynBoard (void);
	~CZynBoard (void);

	// pOptions: after "zynthian:" (may be empty); opens the bus and the
	// interrupt lines, sets the MCP23017 up for them (before its Initialize())
	bool Open (const char *pOptions, CZynMCP23017 *pMCP);

	int Write (const u8 *pBuffer, unsigned nCount) override;
	int WriteRead (const u8 *pWrite, unsigned nWriteCount, u8 *pRead, unsigned nReadCount) override;

	// control port "board": bus, interrupts, transfers, edges, errors
	void Describe (std::string *pReply) const;

private:
	int Transfer (const u8 *pWrite, unsigned nWriteCount, u8 *pRead, unsigned nReadCount);
	bool OpenInterrupts (const std::string &Chip, unsigned nLineA, unsigned nLineB);
	bool PendingEdges (void);		// reads the edge events

private:
	std::string m_Bus;
	int m_nFD = -1;
	unsigned m_nAddress = 0x20;

	// interrupt gating (libgpiod)
	struct gpiod_chip *m_pChip = nullptr;
	struct gpiod_line_request *m_pRequest = nullptr;
	struct gpiod_edge_event_buffer *m_pEvents = nullptr;
	int m_nEventFD = -1;
	std::string m_Chip;
	unsigned m_nLines[2] = {27, 4};

	bool m_bCacheValid = false;
	u8 m_Cache[2] = {0xFF, 0xFF};		// GPIOA, GPIOB
	unsigned m_nBurstUntil = 0;		// millis(): transfer each sample until then
	unsigned m_nLastTransfer = 0;

	std::atomic<unsigned> m_nTransfers {0}, m_nCached {0}, m_nEdges {0}, m_nErrors {0};
};

#endif
