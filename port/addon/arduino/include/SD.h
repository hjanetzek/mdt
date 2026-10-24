//
// SD.h
//
// Teensyduino SD library (FS.h File API) and the subset of SdFat used by
// MD_MIDIFile, on Circle's FatFs. The card is volume "SD:" (first FAT
// partition of emmc1); the application must have created the EMMC device
// before SD.begin().
//
// File objects are shared handles like on Teensy: copies refer to the same
// open file, which is closed by close() or when the last copy is gone.
//
#ifndef _arduino_SD_h
#define _arduino_SD_h

#include "Arduino.h"
#include <memory>

// Teensy FS.h modes
#define FILE_READ		0
#define FILE_WRITE		1	// read/write, create, positioned at the end
#define FILE_WRITE_BEGIN	2	// read/write, create, positioned at the start

// SdFat open flags (subset)
#ifndef O_RDONLY
#define O_RDONLY		0x00
#define O_WRONLY		0x01
#define O_RDWR			0x02
#define O_APPEND		0x08
#define O_CREAT			0x200
#define O_TRUNC			0x400
#define O_EXCL			0x800
#endif
#define O_READ			O_RDONLY
#define O_WRITE			O_WRONLY
#define O_AT_END		0x4000

#define BUILTIN_SDCARD		254

enum SeekMode
{
	SeekSet = 0,
	SeekCur = 1,
	SeekEnd = 2
};

struct DateTimeFields
{
	uint8_t sec, min, hour, wday, mday, mon;	// mon: 0-11
	uint8_t year;					// since 1900
};

class TFatFile;		// FatFs object (file or directory), sd.cpp

class File : public Stream
{
public:
	File (void) {}
	File (std::shared_ptr<TFatFile> pFile) : m_pFile (pFile) {}

	size_t read (void *buf, size_t nbyte);
	int read (void) override;
	int peek (void) override;
	int available (void) override;
	size_t write (uint8_t b) override	{ return write (&b, 1); }
	size_t write (const void *buf, size_t size);
	size_t write (const uint8_t *buf, size_t size) override { return write ((const void *) buf, size); }
	using Print::write;
	void flush (void) override;
	int availableForWrite (void) override	{ return 4096; }

	bool seek (uint64_t pos, int mode = SeekSet);
	uint64_t position (void);
	uint64_t size (void);
	bool truncate (uint64_t size = 0);
	void close (void);
	bool isOpen (void);
	operator bool (void)			{ return isOpen (); }

	const char *name (void);
	bool isDirectory (void);
	File openNextFile (uint8_t mode = 0);
	void rewindDirectory (void);
	bool getModifyTime (DateTimeFields &tm);
	bool getCreateTime (DateTimeFields &tm)	{ return getModifyTime (tm); }

private:
	std::shared_ptr<TFatFile> m_pFile;
};

// SdFat subset (MD_MIDIFile)
class SdFile
{
public:
	SdFile (void);
	~SdFile (void);

	bool open (const char *path, int oflag = O_RDONLY);
	bool close (void);
	bool isOpen (void) const		{ return m_bOpen; }

	int read (void);
	int read (void *buf, size_t nbyte);
	int fgets (char *str, int num, const char *delim = nullptr);

	uint32_t curPosition (void);
	uint32_t fileSize (void);
	bool seekSet (uint32_t pos);
	bool seekCur (int32_t offset);
	bool seekEnd (int32_t offset = 0);

private:
	void *m_pFIL;		// FIL
	bool m_bOpen;
};

class SdFat
{
public:
	bool chdir (const char *path);
	void chvol (void)			{}
};

class SDClass : public SdFat
{
public:
	bool begin (uint8_t csPin = BUILTIN_SDCARD);
	bool mediaPresent (void)		{ return m_bMounted; }

	File open (const char *filepath, uint8_t mode = FILE_READ);
	File open (const String &filepath, uint8_t mode = FILE_READ) { return open (filepath.c_str (), mode); }
	bool exists (const char *filepath);
	bool exists (const String &filepath)	{ return exists (filepath.c_str ()); }
	bool mkdir (const char *filepath);
	bool rename (const char *oldfilepath, const char *newfilepath);
	bool remove (const char *filepath);
	bool remove (const String &filepath)	{ return remove (filepath.c_str ()); }
	bool rmdir (const char *filepath);
	uint64_t usedSize (void);
	uint64_t totalSize (void);

private:
	bool m_bMounted = false;
};

extern SDClass SD;

// legacy SD library classes (card information only)
#define SPI_FULL_SPEED		0
#define SPI_HALF_SPEED		1
#define SPI_QUARTER_SPEED	2
#define SD_CARD_TYPE_SD1	1
#define SD_CARD_TYPE_SD2	2
#define SD_CARD_TYPE_SDHC	3

class Sd2Card
{
public:
	bool init (uint8_t sckRateID = SPI_FULL_SPEED, uint8_t chipSelectPin = BUILTIN_SDCARD)
	{
		return SD.begin (chipSelectPin);
	}

	uint8_t type (void) const		{ return SD_CARD_TYPE_SDHC; }
};

// describes the mounted card, init() is optional
class SdVolume
{
public:
	bool init (Sd2Card &card)		{ return SD.mediaPresent (); }

	uint32_t blocksPerCluster (void) const;
	uint32_t clusterCount (void) const;
	uint8_t fatType (void) const;
};

extern SdVolume volume;		// legacy global of the Teensy SD library

#endif
