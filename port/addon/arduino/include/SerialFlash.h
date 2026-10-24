//
// SerialFlash.h
//
// No serial flash chip here: SerialFlash.open() never finds a file. Only
// needed because TeensyVariablePlayback.h includes its SerialFlash player.
//
#ifndef _arduino_SerialFlash_h
#define _arduino_SerialFlash_h

#include "Arduino.h"

class SerialFlashFile
{
public:
	operator bool (void)				{ return false; }
	uint32_t read (void *buf, uint32_t rdlen)	{ return 0; }
	uint32_t write (const void *buf, uint32_t wrlen) { return 0; }
	void seek (uint32_t n)				{}
	uint32_t position (void)			{ return 0; }
	uint32_t size (void)				{ return 0; }
	uint32_t available (void)			{ return 0; }
	void close (void)				{}
	uint32_t getFlashAddress (void)			{ return 0; }
	void erase (void)				{}
};

class SerialFlashChip
{
public:
	static bool begin (uint8_t pin = 6)		{ return false; }
	static bool ready (void)			{ return false; }
	static bool exists (const char *filename)	{ return false; }
	static bool remove (const char *filename)	{ return false; }
	static SerialFlashFile open (const char *filename) { return SerialFlashFile (); }
};

extern SerialFlashChip SerialFlash;

#endif
