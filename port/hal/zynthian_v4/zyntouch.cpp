//
// zyntouch.cpp
//
#include "zyntouch.h"

static const unsigned GPIOPenIRQ = 17;
static const unsigned Samples = 5;		// median of 5

CZynTouch::CZynTouch (CSPIMaster *pSPI, unsigned nRestoreClockHz)
:	m_pSPI (pSPI),
	m_nRestoreClockHz (nRestoreClockHz),
	m_PenIRQPin (GPIOPenIRQ, GPIOModeInputPullUp)
{
}

boolean CZynTouch::Read (unsigned *pX, unsigned *pY, unsigned *pZ)
{
	if (m_PenIRQPin.Read () != LOW)
	{
		return FALSE;		// not touched, no SPI traffic
	}

	m_pSPI->SetClock (ClockHz);

	unsigned X[Samples], Y[Samples];
	for (unsigned i = 0; i < Samples; i++)
	{
		X[i] = Measure (0xD1);		// X position, reference on
		Y[i] = Measure (0x91);		// Y position
	}

	unsigned nZ1 = Measure (0xB1);
	unsigned nZ2 = Measure (0xC1);
	Measure (0x90);				// power down, PENIRQ enabled

	m_pSPI->SetClock (m_nRestoreClockHz);

	// median
	for (unsigned i = 0; i < Samples; i++)
	{
		for (unsigned j = i + 1; j < Samples; j++)
		{
			if (X[j] < X[i]) { unsigned t = X[i]; X[i] = X[j]; X[j] = t; }
			if (Y[j] < Y[i]) { unsigned t = Y[i]; Y[i] = Y[j]; Y[j] = t; }
		}
	}

	*pX = X[Samples / 2];
	*pY = Y[Samples / 2];
	*pZ = nZ1 + 4095 - nZ2;

	return TRUE;
}

// one conversion: command byte, then 16 bits with the 12 bit result
unsigned CZynTouch::Measure (u8 ucCommand)
{
	u8 TxData[3] = { ucCommand, 0, 0 };
	u8 RxData[3] = { 0, 0, 0 };

	if (m_pSPI->WriteRead (ChipSelect, TxData, RxData, 3) != 3)
	{
		return 0;
	}

	return ((RxData[1] << 8) | RxData[2]) >> 3;
}
