//
// circle/serial.h (Linux host build): UARTs do not exist, Initialize() fails
// and the Arduino serial ports stay inert
//
#ifndef _circle_serial_h
#define _circle_serial_h

#include <circle/interrupt.h>
#include <circle/types.h>

class CSerialDevice
{
public:
	CSerialDevice (CInterruptSystem *pInterrupt, boolean bUseFIQ, unsigned nDevice) {}
	boolean Initialize (unsigned nBaudrate)		{ return FALSE; }
	int Read (void *pBuffer, size_t nCount)		{ return 0; }
	int Write (const void *pBuffer, size_t nCount)	{ return (int) nCount; }
};

#endif
