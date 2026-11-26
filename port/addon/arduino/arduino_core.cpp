//
// arduino_core.cpp
//
// Arduino/Teensyduino runtime on Circle: pins, serial ports, usbMIDI,
// random numbers and Teensy 4.x specifics.
//
#include "Arduino.h"
#include <circle/logger.h>
#include <circle/serial.h>
#include <circle/interrupt.h>
#include <circle/cputhrottle.h>
#include <circle/synchronize.h>
#include <circle/new.h>

static const char From[] = "arduino";

// ---- pins ------------------------------------------------------------------

static const TArduinoPinHandler *s_pPinHandler = nullptr;

void arduino_set_pin_handler (const TArduinoPinHandler *pHandler)
{
	s_pPinHandler = pHandler;
}

void pinMode (uint8_t pin, uint8_t mode)
{
	if (s_pPinHandler && s_pPinHandler->pinMode)
	{
		s_pPinHandler->pinMode (pin, mode);
	}
}

void digitalWrite (uint8_t pin, uint8_t val)
{
	if (s_pPinHandler && s_pPinHandler->digitalWrite)
	{
		s_pPinHandler->digitalWrite (pin, val);
	}
}

uint8_t digitalRead (uint8_t pin)
{
	if (s_pPinHandler && s_pPinHandler->digitalRead)
	{
		return s_pPinHandler->digitalRead (pin);
	}

	return HIGH;		// unconnected input with pull-up: button not pressed
}

void analogWrite (uint8_t pin, int val)
{
	if (s_pPinHandler && s_pPinHandler->analogWrite)
	{
		s_pPinHandler->analogWrite (pin, val);
	}
}

int analogRead (uint8_t pin)
{
	if (s_pPinHandler && s_pPinHandler->analogRead)
	{
		return s_pPinHandler->analogRead (pin);
	}

	return 0;
}

void attachInterrupt (uint8_t pin, void (*function) (void), int mode)
{
	if (s_pPinHandler && s_pPinHandler->attachInterrupt)
	{
		s_pPinHandler->attachInterrupt (pin, function, mode);
	}
}

void detachInterrupt (uint8_t pin)
{
	attachInterrupt (pin, nullptr, 0);
}

// ---- Teensy 4.x specifics ----------------------------------------------------

uint8_t external_psram_size = 16;	// MB, like the MicroDexed-touch PCB

static void (*s_pExtmemHandler) (void *pOld, void *pNew, size_t nSize);

void arduino_set_extmem_handler (void (*pHandler) (void *pOld, void *pNew, size_t nSize))
{
	s_pExtmemHandler = pHandler;
}

static void *ExtmemAllocated (void *pOld, void *pNew, size_t nSize)
{
	if (s_pExtmemHandler && (pNew || !nSize))
	{
		(*s_pExtmemHandler) (pOld, pNew, nSize);
	}

	return pNew;
}

void *extmem_malloc (size_t size)		{ return ExtmemAllocated (nullptr, malloc (size), size); }
void *extmem_calloc (size_t nmemb, size_t size)	{ return ExtmemAllocated (nullptr, calloc (nmemb, size), nmemb * size); }
void *extmem_realloc (void *ptr, size_t size)	{ void *p = realloc (ptr, size); return ExtmemAllocated (ptr, p, size); }

void extmem_free (void *ptr)
{
	if (ptr && s_pExtmemHandler)
	{
		(*s_pExtmemHandler) (ptr, nullptr, 0);
	}
	free (ptr);
}

float tempmonGetTemp (void)
{
	CCPUThrottle *pThrottle = CCPUThrottle::Get ();
	return pThrottle ? (float) pThrottle->GetTemperature () : 50.0f;
}

// no DMA engine shares the sketch's buffers; buffers used by Circle drivers
// are maintained by the drivers
void arm_dcache_flush (void *addr, uint32_t size)	{}
void arm_dcache_delete (void *addr, uint32_t size)	{}
void arm_dcache_flush_delete (void *addr, uint32_t size) {}

CrashReportClass CrashReport;

// ---- random ------------------------------------------------------------------

void randomSeed (unsigned long seed)
{
	if (seed != 0)
	{
		srandom (seed);
	}
}

long random (long howbig)
{
	if (howbig <= 0)
	{
		return 0;
	}

	return random () % howbig;
}

long random (long howsmall, long howbig)
{
	if (howsmall >= howbig)
	{
		return howsmall;
	}

	return random (howbig - howsmall) + howsmall;
}

// ---- serial ports --------------------------------------------------------------

HardwareSerial::HardwareSerial (unsigned nDevice)
:	m_nDevice (nDevice),
	m_pDevice (nullptr),
	m_nRxIndex (0),
	m_nRxCount (0)
{
}

void HardwareSerial::begin (uint32_t baud, uint16_t format)
{
	if (m_nDevice == ~0U || m_pDevice)
	{
		return;
	}

	m_pDevice = new CSerialDevice (CInterruptSystem::Get (), FALSE, m_nDevice);
	if (!m_pDevice->Initialize (baud))
	{
		LOGERR ("Cannot initialize UART%u", m_nDevice);

		delete m_pDevice;
		m_pDevice = nullptr;
	}
}

void HardwareSerial::end (void)
{
	// CSerialDevice cannot be stopped safely, keep it running
}

int HardwareSerial::available (void)
{
	if (   m_nRxIndex == m_nRxCount
	    && m_pDevice)
	{
		int nResult = m_pDevice->Read (m_RxBuffer, sizeof m_RxBuffer);
		m_nRxIndex = 0;
		m_nRxCount = nResult > 0 ? nResult : 0;
	}

	return m_nRxCount - m_nRxIndex;
}

int HardwareSerial::peek (void)
{
	if (!available ())
	{
		return -1;
	}

	return m_RxBuffer[m_nRxIndex];
}

int HardwareSerial::read (void)
{
	if (!available ())
	{
		return -1;
	}

	return m_RxBuffer[m_nRxIndex++];
}

size_t HardwareSerial::write (const uint8_t *buffer, size_t size)
{
	if (!m_pDevice)
	{
		return size;
	}

	int nResult = m_pDevice->Write (buffer, size);

	return nResult > 0 ? nResult : 0;
}

void HardwareSerial::clear (void)
{
	while (read () >= 0)
	{
		// discard
	}
}

usb_serial_class::usb_serial_class (const char *pName)
:	m_pName (pName),
	m_nLineLength (0),
	m_nInHead (0),
	m_nInTail (0)
{
}

int usb_serial_class::available (void)
{
	return m_nInHead - m_nInTail;
}

int usb_serial_class::peek (void)
{
	if (m_nInHead == m_nInTail)
	{
		return -1;
	}

	return m_In[m_nInTail % InSize];
}

int usb_serial_class::read (void)
{
	unsigned nTail = m_nInTail;
	if (__atomic_load_n (&m_nInHead, __ATOMIC_ACQUIRE) == nTail)
	{
		return -1;
	}

	int c = m_In[nTail % InSize];
	__atomic_store_n (&m_nInTail, nTail + 1, __ATOMIC_RELEASE);

	return c;
}

void usb_serial_class::clear (void)
{
	m_nInTail = m_nInHead;
}

size_t usb_serial_class::Feed (const void *pData, size_t nLength)
{
	const u8 *p = (const u8 *) pData;
	size_t i;
	for (i = 0; i < nLength; i++)
	{
		unsigned nHead = m_nInHead;
		if (nHead - m_nInTail >= InSize)
		{
			break;
		}

		m_In[nHead % InSize] = p[i];
		__atomic_store_n (&m_nInHead, nHead + 1, __ATOMIC_RELEASE);
	}

	return i;
}

void usb_serial_class::flush (void)
{
	if (m_nLineLength > 0)
	{
		m_Line[m_nLineLength] = '\0';
		CLogger::Get ()->Write (m_pName, LogNotice, "%s", m_Line);
		m_nLineLength = 0;
	}
}

size_t usb_serial_class::write (const uint8_t *buffer, size_t size)
{
	for (size_t i = 0; i < size; i++)
	{
		char c = buffer[i];
		if (c == '\n')
		{
			if (m_nLineLength == 0)
			{
				m_Line[m_nLineLength++] = ' ';	// keep empty lines
			}

			flush ();
		}
		else if (c != '\r')
		{
			if (c < ' ' && c != '\t')
			{
				c = '.';			// binary data
			}

			m_Line[m_nLineLength++] = c;
			if (m_nLineLength >= sizeof m_Line - 1)
			{
				flush ();
			}
		}
	}

	return size;
}

usb_serial_class Serial ("Serial");
usb_serial_class SerialUSB1 ("SerialUSB1");
HardwareSerial Serial1 (0);			// UART0
HardwareSerial Serial2 (~0U);
HardwareSerial Serial3 (~0U);
HardwareSerial Serial4 (~0U);
HardwareSerial Serial5 (~0U);
HardwareSerial Serial6 (~0U);
HardwareSerial Serial7 (~0U);
HardwareSerial Serial8 (~0U);

// ---- usbMIDI -------------------------------------------------------------------

usb_midi_class usbMIDI;

// ---- inert peripherals ---------------------------------------------------------

#include "SPI.h"
#include "EEPROM.h"
#include "SerialFlash.h"

SPIClass SPI;
SPIClass SPI1;
SPIClass SPI2;
EEPROMClass EEPROM;
SerialFlashChip SerialFlash;
