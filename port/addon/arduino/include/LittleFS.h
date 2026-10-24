//
// LittleFS.h
//
// No LittleFS media here: open() never finds a file. Only needed because
// TeensyVariablePlayback.h includes its LittleFS player.
//
#ifndef _arduino_LittleFS_h
#define _arduino_LittleFS_h

#include "SD.h"

class LittleFS
{
public:
	File open (const char *filepath, uint8_t mode = FILE_READ)	{ return File (); }
	bool exists (const char *filepath)				{ return false; }
	bool mkdir (const char *filepath)				{ return false; }
	bool remove (const char *filepath)				{ return false; }
	bool rmdir (const char *filepath)				{ return false; }
	uint64_t usedSize (void)					{ return 0; }
	uint64_t totalSize (void)					{ return 0; }
};

#endif
