//
// sd.cpp
//
// Teensyduino SD library on Circle's FatFs, see SD.h.
//
#include "SD.h"
#include <circle/logger.h>
#include <circle/util.h>
#include <fatfs/ff.h>

static const char From[] = "sd";

static FATFS s_FileSystem;

// absolute Arduino paths are on the card, relative ones in the current
// directory (SdFat::chdir)
static const char *FatPath (const char *pPath, char *pBuffer, size_t nSize)
{
	if (pPath[0] != '/')
	{
		return pPath;
	}

	snprintf (pBuffer, nSize, "SD:%s", pPath);

	return pBuffer;
}

#define FATPATH(path)	char _buf[FF_MAX_LFN + 8]; const char *pFatPath = FatPath (path, _buf, sizeof _buf)

class TFatFile
{
public:
	TFatFile (const char *pPath, bool bDirectory)
	:	m_bOpen (true),
		m_bDirectory (bDirectory),
		m_nPeek (-1)
	{
		const char *p = strrchr (pPath, '/');
		snprintf (m_Name, sizeof m_Name, "%s", p ? p + 1 : pPath);

		// a directory path for openNextFile()
		snprintf (m_Path, sizeof m_Path, "%s", pPath);
		size_t n = strlen (m_Path);
		if (n > 1 && m_Path[n - 1] == '/')
		{
			m_Path[n - 1] = '\0';
		}
	}

	~TFatFile (void)
	{
		Close ();
	}

	void Close (void)
	{
		if (!m_bOpen)
		{
			return;
		}

		if (m_bDirectory)
		{
			f_closedir (&m_Dir);
		}
		else
		{
			f_close (&m_File);
		}

		m_bOpen = false;
	}

	bool m_bOpen;
	bool m_bDirectory;
	int m_nPeek;		// not used for directories
	FIL m_File;
	DIR m_Dir;
	char m_Name[FF_MAX_LFN + 1];
	char m_Path[FF_MAX_LFN + 1];
};

// ---- File --------------------------------------------------------------------

size_t File::read (void *buf, size_t nbyte)
{
	if (!isOpen () || m_pFile->m_bDirectory || nbyte == 0)
	{
		return 0;
	}

	u8 *p = (u8 *) buf;
	size_t nDone = 0;
	if (m_pFile->m_nPeek >= 0)
	{
		*p++ = m_pFile->m_nPeek;
		m_pFile->m_nPeek = -1;
		nDone = 1;
		nbyte--;
	}

	UINT nRead = 0;
	if (nbyte > 0 && f_read (&m_pFile->m_File, p, nbyte, &nRead) != FR_OK)
	{
		return nDone;
	}

	return nDone + nRead;
}

int File::read (void)
{
	u8 c;

	return read (&c, 1) == 1 ? c : -1;
}

int File::peek (void)
{
	if (!isOpen () || m_pFile->m_bDirectory)
	{
		return -1;
	}

	if (m_pFile->m_nPeek < 0)
	{
		u8 c;
		UINT nRead;
		if (f_read (&m_pFile->m_File, &c, 1, &nRead) != FR_OK || nRead != 1)
		{
			return -1;
		}

		m_pFile->m_nPeek = c;
	}

	return m_pFile->m_nPeek;
}

int File::available (void)
{
	if (!isOpen () || m_pFile->m_bDirectory)
	{
		return 0;
	}

	uint64_t nLeft =   f_size (&m_pFile->m_File) - f_tell (&m_pFile->m_File)
			 + (m_pFile->m_nPeek >= 0 ? 1 : 0);

	return nLeft > 0x7FFFFFFF ? 0x7FFFFFFF : (int) nLeft;
}

size_t File::write (const void *buf, size_t size)
{
	if (!isOpen () || m_pFile->m_bDirectory)
	{
		return 0;
	}

	if (m_pFile->m_nPeek >= 0)	// undo read ahead
	{
		f_lseek (&m_pFile->m_File, f_tell (&m_pFile->m_File) - 1);
		m_pFile->m_nPeek = -1;
	}

	UINT nWritten = 0;
	f_write (&m_pFile->m_File, buf, size, &nWritten);

	return nWritten;
}

void File::flush (void)
{
	if (isOpen () && !m_pFile->m_bDirectory)
	{
		f_sync (&m_pFile->m_File);
	}
}

bool File::seek (uint64_t pos, int mode)
{
	if (!isOpen () || m_pFile->m_bDirectory)
	{
		return false;
	}

	FIL *pFIL = &m_pFile->m_File;
	uint64_t nCurrent = f_tell (pFIL) - (m_pFile->m_nPeek >= 0 ? 1 : 0);
	switch (mode)
	{
	case SeekSet:	break;
	case SeekCur:	pos = nCurrent + (int64_t) pos;		break;
	case SeekEnd:	pos = f_size (pFIL) + (int64_t) pos;	break;
	default:	return false;
	}

	m_pFile->m_nPeek = -1;

	return f_lseek (pFIL, pos) == FR_OK;
}

uint64_t File::position (void)
{
	if (!isOpen () || m_pFile->m_bDirectory)
	{
		return 0;
	}

	return f_tell (&m_pFile->m_File) - (m_pFile->m_nPeek >= 0 ? 1 : 0);
}

uint64_t File::size (void)
{
	if (!isOpen () || m_pFile->m_bDirectory)
	{
		return 0;
	}

	return f_size (&m_pFile->m_File);
}

bool File::truncate (uint64_t size)
{
	if (!seek (size))
	{
		return false;
	}

	return f_truncate (&m_pFile->m_File) == FR_OK;
}

void File::close (void)
{
	if (m_pFile)
	{
		m_pFile->Close ();
		m_pFile.reset ();
	}
}

bool File::isOpen (void)
{
	return m_pFile && m_pFile->m_bOpen;
}

const char *File::name (void)
{
	return m_pFile ? m_pFile->m_Name : "";
}

bool File::isDirectory (void)
{
	return isOpen () && m_pFile->m_bDirectory;
}

File File::openNextFile (uint8_t mode)
{
	if (!isDirectory ())
	{
		return File ();
	}

	FILINFO Info;
	if (   f_readdir (&m_pFile->m_Dir, &Info) != FR_OK
	    || Info.fname[0] == '\0')
	{
		return File ();
	}

	char Path[2 * FF_MAX_LFN + 2];
	snprintf (Path, sizeof Path, "%s/%s",
		  strcmp (m_pFile->m_Path, "/") == 0 ? "" : m_pFile->m_Path, Info.fname);

	return SD.open (Path, mode);
}

void File::rewindDirectory (void)
{
	if (isDirectory ())
	{
		f_rewinddir (&m_pFile->m_Dir);
	}
}

bool File::getModifyTime (DateTimeFields &tm)
{
	if (!m_pFile)
	{
		return false;
	}

	FATPATH (m_pFile->m_Path);
	FILINFO Info;
	if (f_stat (pFatPath, &Info) != FR_OK)
	{
		return false;
	}

	tm.year = (Info.fdate >> 9) + 80;
	tm.mon = ((Info.fdate >> 5) & 15) - 1;
	tm.mday = Info.fdate & 31;
	tm.hour = Info.ftime >> 11;
	tm.min = (Info.ftime >> 5) & 63;
	tm.sec = (Info.ftime & 31) * 2;
	tm.wday = 0;

	return true;
}

// ---- SDClass -------------------------------------------------------------------

bool SDClass::begin (uint8_t csPin)
{
	if (m_bMounted)
	{
		return true;
	}

	FRESULT Result = f_mount (&s_FileSystem, "SD:", 1);
	if (Result != FR_OK)
	{
		LOGWARN ("Cannot mount SD card (%d)", Result);

		return false;
	}

	f_chdrive ("SD:");
	m_bMounted = true;

	return true;
}

File SDClass::open (const char *filepath, uint8_t mode)
{
	if (!m_bMounted || !filepath)
	{
		return File ();
	}

	FATPATH (filepath);

	FILINFO Info;
	bool bRoot = strcmp (filepath, "/") == 0;
	if (bRoot || (f_stat (pFatPath, &Info) == FR_OK && (Info.fattrib & AM_DIR)))
	{
		auto pFile = std::make_shared<TFatFile> (filepath, true);
		if (f_opendir (&pFile->m_Dir, bRoot ? "SD:/" : pFatPath) != FR_OK)
		{
			pFile->m_bOpen = false;

			return File ();
		}

		return File (pFile);
	}

	BYTE nMode = FA_READ;
	if (mode == FILE_WRITE)
	{
		nMode = FA_READ | FA_WRITE | FA_OPEN_APPEND;
	}
	else if (mode == FILE_WRITE_BEGIN)
	{
		nMode = FA_READ | FA_WRITE | FA_OPEN_ALWAYS;
	}

	auto pFile = std::make_shared<TFatFile> (filepath, false);
	if (f_open (&pFile->m_File, pFatPath, nMode) != FR_OK)
	{
		pFile->m_bOpen = false;

		return File ();
	}

	return File (pFile);
}

bool SDClass::exists (const char *filepath)
{
	if (!m_bMounted)
	{
		return false;
	}

	if (strcmp (filepath, "/") == 0)
	{
		return true;
	}

	FATPATH (filepath);
	FILINFO Info;

	return f_stat (pFatPath, &Info) == FR_OK;
}

bool SDClass::mkdir (const char *filepath)
{
	if (!m_bMounted || !filepath || !*filepath)
	{
		return false;
	}

	// SdFat (Teensy) creates missing parent directories (mkdir(path,
	// pFlag = true) is its default), and MDT relies on that, e.g. for
	// /DEXED/<pool>/FAVCFG/<bank> (favourites), /CUSTOM/<category>
	// (noisemaker) and /DEXED/<pool>/<bank> (voice categories). FatFs's
	// f_mkdir() creates one level only, so walk the path here.
	char Path[FF_MAX_LFN + 1];
	snprintf (Path, sizeof Path, "%s", filepath);
	size_t nLen = strlen (Path);
	while (nLen > 1 && Path[nLen - 1] == '/')
	{
		Path[--nLen] = '\0';
	}

	FILINFO Info;
	for (size_t nPos = 1; nPos <= nLen; nPos++)
	{
		if (nPos < nLen && Path[nPos] != '/')
		{
			continue;
		}

		char chSaved = Path[nPos];
		Path[nPos] = '\0';

		FATPATH (Path);
		bool bExists = f_stat (pFatPath, &Info) == FR_OK;
		if (bExists && !(Info.fattrib & AM_DIR))
		{
			return false;			// a file is in the way
		}
		if (!bExists)
		{
			FRESULT Result = f_mkdir (pFatPath);
			if (Result != FR_OK && Result != FR_EXIST)
			{
				return false;
			}
		}

		Path[nPos] = chSaved;
	}

	return true;
}

bool SDClass::rename (const char *oldfilepath, const char *newfilepath)
{
	FATPATH (oldfilepath);

	// FatFs: the new name is on the same volume and has no drive prefix
	return m_bMounted && f_rename (pFatPath, newfilepath) == FR_OK;
}

bool SDClass::remove (const char *filepath)
{
	FATPATH (filepath);

	return m_bMounted && f_unlink (pFatPath) == FR_OK;
}

bool SDClass::rmdir (const char *filepath)
{
	return remove (filepath);
}

uint64_t SDClass::totalSize (void)
{
	if (!m_bMounted)
	{
		return 0;
	}

	return (uint64_t) (s_FileSystem.n_fatent - 2) * s_FileSystem.csize * FF_MIN_SS;
}

uint64_t SDClass::usedSize (void)
{
	DWORD nFree;
	FATFS *pFS;
	if (!m_bMounted || f_getfree ("SD:", &nFree, &pFS) != FR_OK)
	{
		return 0;
	}

	return totalSize () - (uint64_t) nFree * pFS->csize * FF_MIN_SS;
}

uint32_t SdVolume::blocksPerCluster (void) const
{
	return SD.mediaPresent () ? s_FileSystem.csize : 0;
}

uint32_t SdVolume::clusterCount (void) const
{
	return SD.mediaPresent () ? s_FileSystem.n_fatent - 2 : 0;
}

uint8_t SdVolume::fatType (void) const
{
	if (!SD.mediaPresent ())
	{
		return 0;
	}

	return   s_FileSystem.fs_type == FS_FAT12 ? 12
	       : s_FileSystem.fs_type == FS_FAT16 ? 16 : 32;
}

SdVolume volume;

bool SdFat::chdir (const char *path)
{
	FATPATH (path);

	return f_chdir (pFatPath) == FR_OK;
}

SDClass SD;

// ---- SdFile ------------------------------------------------------------------

SdFile::SdFile (void)
:	m_pFIL (new FIL),
	m_bOpen (false)
{
}

SdFile::~SdFile (void)
{
	close ();
	delete (FIL *) m_pFIL;
}

bool SdFile::open (const char *path, int oflag)
{
	close ();

	BYTE nMode = FA_READ;
	if (oflag & (O_WRONLY | O_RDWR))
	{
		nMode |= FA_WRITE;
	}
	if (oflag & O_CREAT)
	{
		nMode |= (oflag & O_TRUNC) ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS;
	}

	FATPATH (path);
	m_bOpen = f_open ((FIL *) m_pFIL, pFatPath, nMode) == FR_OK;
	if (m_bOpen && (oflag & (O_AT_END | O_APPEND)))
	{
		f_lseek ((FIL *) m_pFIL, f_size ((FIL *) m_pFIL));
	}

	return m_bOpen;
}

bool SdFile::close (void)
{
	if (!m_bOpen)
	{
		return false;
	}

	m_bOpen = false;

	return f_close ((FIL *) m_pFIL) == FR_OK;
}

int SdFile::read (void)
{
	u8 c;

	return read (&c, 1) == 1 ? c : -1;
}

int SdFile::read (void *buf, size_t nbyte)
{
	UINT nRead;
	if (!m_bOpen || f_read ((FIL *) m_pFIL, buf, nbyte, &nRead) != FR_OK)
	{
		return -1;
	}

	return nRead;
}

// SdFat semantics: reads up to num-1 characters, stops after a delimiter
// (default '\n'), returns the length or -1
int SdFile::fgets (char *str, int num, const char *delim)
{
	int n = 0;
	while (n < num - 1)
	{
		int c = read ();
		if (c < 0)
		{
			break;
		}

		str[n++] = c;

		if (delim ? strchr (delim, c) != nullptr : c == '\n')
		{
			break;
		}
	}

	str[n] = '\0';

	return n > 0 ? n : -1;
}

uint32_t SdFile::curPosition (void)
{
	return m_bOpen ? f_tell ((FIL *) m_pFIL) : 0;
}

uint32_t SdFile::fileSize (void)
{
	return m_bOpen ? f_size ((FIL *) m_pFIL) : 0;
}

bool SdFile::seekSet (uint32_t pos)
{
	return m_bOpen && f_lseek ((FIL *) m_pFIL, pos) == FR_OK;
}

bool SdFile::seekCur (int32_t offset)
{
	return seekSet (curPosition () + offset);
}

bool SdFile::seekEnd (int32_t offset)
{
	return seekSet (fileSize () + offset);
}
