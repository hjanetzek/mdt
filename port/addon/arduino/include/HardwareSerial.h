//
// HardwareSerial.h
//
// Teensy serial ports on Circle:
//  Serial, SerialUSB1	USB serial on Teensy; here output goes to the Circle
//			logger (line buffered), input comes from
//			usb_serial_class::Feed() (e.g. a network console)
//  Serial1		UART0 (GPIO14/15, DIN MIDI on the Zynthian)
//  Serial2..Serial8	not connected: accept output, never receive
//
#ifndef _arduino_HardwareSerial_h
#define _arduino_HardwareSerial_h

#include "Stream.h"

#define SERIAL_8N1	0x00

class CSerialDevice;

class HardwareSerial : public Stream
{
public:
	HardwareSerial (unsigned nDevice);	// nDevice: Circle UART number, ~0U: none

	void begin (uint32_t baud, uint16_t format = SERIAL_8N1);
	void end (void);

	int available (void) override;
	int peek (void) override;
	int read (void) override;
	void flush (void) override		{}
	int availableForWrite (void) override	{ return 64; }

	size_t write (uint8_t c) override	{ return write (&c, 1); }
	size_t write (const uint8_t *buffer, size_t size) override;
	using Print::write;

	operator bool (void)			{ return true; }

	void clear (void);

private:
	unsigned m_nDevice;
	CSerialDevice *m_pDevice;

	uint8_t m_RxBuffer[64];			// CSerialDevice has no available()
	unsigned m_nRxIndex;
	unsigned m_nRxCount;
};

class usb_serial_class : public Stream
{
public:
	usb_serial_class (const char *pName);

	void begin (long baud = 0)		{}
	void end (void)				{}

	int available (void) override;
	int peek (void) override;
	int read (void) override;
	void flush (void) override;
	int availableForWrite (void) override	{ return 1024; }
	void clear (void);

	size_t write (uint8_t c) override	{ return write (&c, 1); }
	size_t write (const uint8_t *buffer, size_t size) override;
	using Print::write;

	operator bool (void)			{ return true; }
	uint32_t baud (void)			{ return 12000000; }
	uint8_t dtr (void)			{ return 1; }
	uint8_t rts (void)			{ return 1; }

	// input from the host side (core 0); returns the number of bytes taken
	size_t Feed (const void *pData, size_t nLength);

private:
	const char *m_pName;

	char m_Line[200];
	unsigned m_nLineLength;

	static const unsigned InSize = 1024;	// power of 2
	uint8_t m_In[InSize];
	volatile unsigned m_nInHead;
	volatile unsigned m_nInTail;
};

extern usb_serial_class Serial;
extern usb_serial_class SerialUSB1;
extern HardwareSerial Serial1;
extern HardwareSerial Serial2;
extern HardwareSerial Serial3;
extern HardwareSerial Serial4;
extern HardwareSerial Serial5;
extern HardwareSerial Serial6;
extern HardwareSerial Serial7;
extern HardwareSerial Serial8;

#endif
