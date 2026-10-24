//
// EEPROM.h
//
// Teensy EEPROM emulation API. MicroDexed-touch keeps its settings on the
// SD card; this EEPROM lives in RAM only and is erased (0xFF) at boot.
//
#ifndef _arduino_EEPROM_h
#define _arduino_EEPROM_h

#include "Arduino.h"

#define E2END	0x10BB		// Teensy 4.1: 4284 bytes

class EEPROMClass
{
public:
	EEPROMClass (void)				{ memset (m_Data, 0xFF, sizeof m_Data); }

	uint8_t read (int idx)				{ return valid (idx) ? m_Data[idx] : 0xFF; }
	void write (int idx, uint8_t val)		{ if (valid (idx)) m_Data[idx] = val; }
	void update (int idx, uint8_t val)		{ write (idx, val); }
	uint16_t length (void)				{ return E2END + 1; }
	uint8_t &operator[] (int idx)			{ return m_Data[valid (idx) ? idx : 0]; }

	template <typename T> T &get (int idx, T &t)
	{
		if (idx >= 0 && idx + sizeof (T) <= sizeof m_Data)
		{
			memcpy (&t, m_Data + idx, sizeof (T));
		}

		return t;
	}

	template <typename T> const T &put (int idx, const T &t)
	{
		if (idx >= 0 && idx + sizeof (T) <= sizeof m_Data)
		{
			memcpy (m_Data + idx, &t, sizeof (T));
		}

		return t;
	}

private:
	bool valid (int idx)				{ return idx >= 0 && idx <= E2END; }

	uint8_t m_Data[E2END + 1];
};

extern EEPROMClass EEPROM;

#endif
