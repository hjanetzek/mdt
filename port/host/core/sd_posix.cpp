//
// sd_posix.cpp
//
// Teensyduino SD library (SD.h: File, SDClass, SdFat, SdFile, SdVolume) on
// POSIX files for the Linux host build: the card is a directory (mdt --sd
// DIR, host_sd_dir()). The same API as addon/arduino/sd.cpp (FatFs; the
// Circle and Android builds), so MDT and the port compile unchanged.
//
// - FAT is case-insensitive, Linux isn't: a path component that doesn't
//   exist as written is looked up case-insensitively in its directory (MDT's
//   paths and the card's names may differ in case, e.g. "/DRUMS/Tomlow.wav"
//   vs TomLow.wav); a new file keeps the name as written.
// - Directories list in name order (case-insensitive), without "." and ".."
//   and hidden files (".*": the host's, e.g. .directory, .DS_Store).
// - The card's size (SD.totalSize(), SdVolume): the file system's (statvfs),
//   between 2 GB and 1 TB: MDT rejects cards below 1 GB, and its size
//   computations (blocks per cluster x clusters) are 32-bit.
// - Locking as with FatFs (FF_FS_REENTRANT: each call holds the volume): the
//   card's state (mount, current directory) and the path lookups are under
//   one lock; a File's own operations are its caller's, as with sd.cpp.
//
#include "SD.h"
#include <circle/logger.h>
#include <dirent.h>
#include <errno.h>
#include <mutex>
#include <set>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <strings.h>

static const char From[] = "sd";

static std::recursive_mutex s_Lock;
static std::string s_Root;		// the card's directory (absolute), "" none
static std::string s_Cwd = "/";		// SdFat::chdir(), a card path

void host_sd_dir (const char *pPath)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	s_Root.clear ();
	if (!pPath || !*pPath)
	{
		return;
	}

	char *pReal = realpath (pPath, nullptr);
	s_Root = pReal ? pReal : pPath;
	free (pReal);
	while (s_Root.size () > 1 && s_Root.back () == '/')
	{
		s_Root.pop_back ();
	}
}

// ---- paths ---------------------------------------------------------------------

// the components of a card path (absolute or relative to the current
// directory), "." and ".." resolved
static std::vector<std::string> Components (const char *pPath)
{
	std::vector<std::string> Result;

	std::string Path = pPath;
	if (Path.empty () || Path[0] != '/')
	{
		Path = s_Cwd + "/" + Path;
	}

	size_t nPos = 0;
	while (nPos < Path.size ())
	{
		size_t nEnd = Path.find ('/', nPos);
		if (nEnd == std::string::npos)
		{
			nEnd = Path.size ();
		}
		std::string Name = Path.substr (nPos, nEnd - nPos);
		nPos = nEnd + 1;

		if (Name.empty () || Name == ".")
		{
			continue;
		}
		if (Name == "..")
		{
			if (!Result.empty ())
			{
				Result.pop_back ();
			}
			continue;
		}

		Result.push_back (Name);
	}

	return Result;
}

// a name in a host directory that matches Name ignoring case ("" none; the
// first in name order if there are several)
static std::string FindNoCase (const std::string &Dir, const std::string &Name)
{
	std::string Found;
	DIR *pDir = opendir (Dir.c_str ());
	if (!pDir)
	{
		return Found;
	}

	while (dirent *pEntry = readdir (pDir))
	{
		if (   strcasecmp (pEntry->d_name, Name.c_str ()) == 0
		    && (Found.empty () || strcmp (pEntry->d_name, Found.c_str ()) < 0))
		{
			Found = pEntry->d_name;
		}
	}
	closedir (pDir);

	return Found;
}

// a card path as a host path: each component as written if it exists, else
// its case-insensitive match, else as written (a new name); CardPath: the
// normalized card path with the names found. false: no card
static bool HostPath (const char *pPath, std::string *pHostPath, std::string *pCardPath = nullptr)
{
	if (s_Root.empty () || !pPath)
	{
		return false;
	}

	std::string Host = s_Root;
	std::string Card;
	bool bCaseFixed = false;
	for (const std::string &Name : Components (pPath))
	{
		std::string Next = Host + "/" + Name;
		struct stat Stat;
		if (lstat (Next.c_str (), &Stat) != 0)
		{
			std::string Match = FindNoCase (Host, Name);
			if (!Match.empty ())
			{
				Next = Host + "/" + Match;
				Card += "/" + Match;
				Host = Next;
				bCaseFixed = true;

				continue;
			}
		}

		Card += "/" + Name;
		Host = Next;
	}

	if (bCaseFixed)
	{
		// once per path: where MDT's names and the card's differ in case
		static std::set<std::string> s_Logged;
		if (s_Logged.insert (pPath).second)
		{
			LOGDBG ("%s: %s (case)", pPath, Card.c_str ());
		}
	}

	*pHostPath = Host;
	if (pCardPath)
	{
		*pCardPath = Card.empty () ? "/" : Card;
	}

	return true;
}

static const char *BaseName (const std::string &CardPath)
{
	size_t nPos = CardPath.rfind ('/');

	return CardPath.c_str () + (nPos == std::string::npos ? 0 : nPos + 1);
}

// ---- TFatFile ------------------------------------------------------------------

class TFatFile
{
public:
	TFatFile (const std::string &CardPath, const std::string &HostPath)
	:	m_CardPath (CardPath),
		m_HostPath (HostPath),
		m_pFile (nullptr),
		m_bDirectory (false),
		m_bWriting (false),
		m_nNext (0)
	{
	}

	~TFatFile (void)
	{
		Close ();
	}

	void Close (void)
	{
		if (m_pFile)
		{
			fclose (m_pFile);
			m_pFile = nullptr;
		}
		m_bDirectory = false;
		m_Entries.clear ();
	}

	bool IsOpen (void) const	{ return m_pFile || m_bDirectory; }

	// stdio: a seek between reading and writing
	void ForRead (void)
	{
		if (m_bWriting)
		{
			fflush (m_pFile);
			m_bWriting = false;
		}
	}

	void ForWrite (void)
	{
		if (!m_bWriting)
		{
			fseeko (m_pFile, 0, SEEK_CUR);
			m_bWriting = true;
		}
	}

	// the directory's entries, in name order
	void ReadDirectory (void)
	{
		m_Entries.clear ();
		m_nNext = 0;

		DIR *pDir = opendir (m_HostPath.c_str ());
		if (!pDir)
		{
			return;
		}
		while (dirent *pEntry = readdir (pDir))
		{
			if (pEntry->d_name[0] != '.')	// ".", ".." and hidden files
			{
				m_Entries.push_back (pEntry->d_name);
			}
		}
		closedir (pDir);

		std::sort (m_Entries.begin (), m_Entries.end (),
			   [] (const std::string &A, const std::string &B)
			   {
				   int n = strcasecmp (A.c_str (), B.c_str ());
				   return n != 0 ? n < 0 : A < B;
			   });
	}

	std::string m_CardPath;
	std::string m_HostPath;
	FILE *m_pFile;
	bool m_bDirectory;
	bool m_bWriting;
	std::vector<std::string> m_Entries;
	size_t m_nNext;
};

// ---- File --------------------------------------------------------------------

size_t File::read (void *buf, size_t nbyte)
{
	if (!m_pFile || !m_pFile->m_pFile || nbyte == 0)
	{
		return 0;
	}

	m_pFile->ForRead ();

	return fread (buf, 1, nbyte, m_pFile->m_pFile);
}

int File::read (void)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return -1;
	}

	m_pFile->ForRead ();
	int c = getc (m_pFile->m_pFile);

	return c == EOF ? -1 : c;
}

int File::peek (void)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return -1;
	}

	m_pFile->ForRead ();
	int c = getc (m_pFile->m_pFile);
	if (c == EOF)
	{
		return -1;
	}
	ungetc (c, m_pFile->m_pFile);

	return c;
}

int File::available (void)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return 0;
	}

	uint64_t nSize = size ();
	uint64_t nPos = position ();
	uint64_t nLeft = nSize > nPos ? nSize - nPos : 0;

	return nLeft > 0x7FFFFFFF ? 0x7FFFFFFF : (int) nLeft;
}

size_t File::write (const void *buf, size_t size)
{
	if (!m_pFile || !m_pFile->m_pFile || size == 0)
	{
		return 0;
	}

	m_pFile->ForWrite ();

	return fwrite (buf, 1, size, m_pFile->m_pFile);
}

void File::flush (void)
{
	if (m_pFile && m_pFile->m_pFile)
	{
		fflush (m_pFile->m_pFile);
	}
}

bool File::seek (uint64_t pos, int mode)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return false;
	}

	int nWhence;
	switch (mode)
	{
	case SeekSet:	nWhence = SEEK_SET;	break;
	case SeekCur:	nWhence = SEEK_CUR;	break;
	case SeekEnd:	nWhence = SEEK_END;	break;
	default:	return false;
	}

	m_pFile->m_bWriting = false;	// fseeko() switches

	return fseeko (m_pFile->m_pFile, (off_t) (int64_t) pos, nWhence) == 0;
}

uint64_t File::position (void)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return 0;
	}

	off_t nPos = ftello (m_pFile->m_pFile);

	return nPos < 0 ? 0 : nPos;
}

uint64_t File::size (void)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return 0;
	}

	if (m_pFile->m_bWriting)
	{
		fflush (m_pFile->m_pFile);
	}

	struct stat Stat;
	if (fstat (fileno (m_pFile->m_pFile), &Stat) != 0)
	{
		return 0;
	}

	return Stat.st_size;
}

bool File::truncate (uint64_t size)
{
	if (!m_pFile || !m_pFile->m_pFile)
	{
		return false;
	}

	fflush (m_pFile->m_pFile);

	return    ftruncate (fileno (m_pFile->m_pFile), (off_t) size) == 0
	       && seek (size);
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
	return m_pFile && m_pFile->IsOpen ();
}

const char *File::name (void)
{
	return m_pFile ? BaseName (m_pFile->m_CardPath) : "";
}

bool File::isDirectory (void)
{
	return isOpen () && m_pFile->m_bDirectory;
}

File File::openNextFile (uint8_t mode)
{
	if (!isDirectory () || m_pFile->m_nNext >= m_pFile->m_Entries.size ())
	{
		return File ();
	}

	const std::string &Dir = m_pFile->m_CardPath;
	std::string Path = (Dir == "/" ? "" : Dir) + "/" + m_pFile->m_Entries[m_pFile->m_nNext++];

	return SD.open (Path.c_str (), mode);
}

void File::rewindDirectory (void)
{
	if (isDirectory ())
	{
		m_pFile->ReadDirectory ();
	}
}

bool File::getModifyTime (DateTimeFields &tm)
{
	struct stat Stat;
	if (!m_pFile || stat (m_pFile->m_HostPath.c_str (), &Stat) != 0)
	{
		return false;
	}

	struct tm Local;
	localtime_r (&Stat.st_mtime, &Local);
	tm.sec = Local.tm_sec;
	tm.min = Local.tm_min;
	tm.hour = Local.tm_hour;
	tm.wday = Local.tm_wday;
	tm.mday = Local.tm_mday;
	tm.mon = Local.tm_mon;
	tm.year = Local.tm_year;

	return true;
}

// ---- SDClass -------------------------------------------------------------------

bool SDClass::begin (uint8_t csPin)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	if (m_bMounted)
	{
		return true;
	}

	struct stat Stat;
	if (s_Root.empty () || stat (s_Root.c_str (), &Stat) != 0 || !S_ISDIR (Stat.st_mode))
	{
		if (!s_Root.empty ())
		{
			LOGWARN ("No SD card directory %s", s_Root.c_str ());
		}

		return false;
	}

	s_Cwd = "/";
	m_bMounted = true;
	LOGNOTE ("SD card: %s", s_Root.c_str ());

	return true;
}

File SDClass::open (const char *filepath, uint8_t mode)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	std::string Host, Card;
	if (!m_bMounted || !HostPath (filepath, &Host, &Card))
	{
		return File ();
	}

	auto pFile = std::make_shared<TFatFile> (Card, Host);

	struct stat Stat;
	if (stat (Host.c_str (), &Stat) == 0 && S_ISDIR (Stat.st_mode))
	{
		pFile->m_bDirectory = true;
		pFile->ReadDirectory ();

		return File (pFile);
	}

	FILE *pStream;
	if (mode == FILE_WRITE || mode == FILE_WRITE_BEGIN)
	{
		// read/write, created if missing, not truncated
		pStream = fopen (Host.c_str (), "r+b");
		if (!pStream && errno == ENOENT)
		{
			pStream = fopen (Host.c_str (), "w+b");
		}
		if (pStream && mode == FILE_WRITE)
		{
			fseeko (pStream, 0, SEEK_END);
		}
	}
	else
	{
		pStream = fopen (Host.c_str (), "rb");
	}

	if (!pStream)
	{
		return File ();
	}

	pFile->m_pFile = pStream;

	return File (pFile);
}

bool SDClass::exists (const char *filepath)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	std::string Host;
	struct stat Stat;

	return m_bMounted && HostPath (filepath, &Host) && stat (Host.c_str (), &Stat) == 0;
}

bool SDClass::mkdir (const char *filepath)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	std::string Host;
	if (!m_bMounted || !HostPath (filepath, &Host))
	{
		return false;
	}

	// SdFat (Teensy) creates missing parent directories (mkdir(path,
	// pFlag = true) is its default), and MDT relies on that (e.g.
	// /DEXED/<pool>/FAVCFG/<bank>): every level of the path, as sd.cpp
	for (size_t nPos = Host.find ('/', 1); ; nPos = Host.find ('/', nPos + 1))
	{
		const std::string Part = Host.substr (0, nPos);
		struct stat Stat;
		if (stat (Part.c_str (), &Stat) == 0)
		{
			if (!S_ISDIR (Stat.st_mode))
			{
				return false;		// a file is in the way
			}
		}
		else if (::mkdir (Part.c_str (), 0755) != 0 && errno != EEXIST)
		{
			return false;
		}
		if (nPos == std::string::npos)
		{
			return true;
		}
	}
}

bool SDClass::rename (const char *oldfilepath, const char *newfilepath)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	std::string Old, New;
	if (!m_bMounted || !HostPath (oldfilepath, &Old) || !HostPath (newfilepath, &New))
	{
		return false;
	}

	struct stat Stat;
	if (lstat (Old.c_str (), &Stat) != 0)
	{
		return false;
	}

	if (New == Old)		// only the case differs: the new name as written
	{
		std::string Dir = New.substr (0, New.rfind ('/'));
		const char *p = strrchr (newfilepath, '/');
		New = Dir + "/" + (p ? p + 1 : newfilepath);
	}
	else if (lstat (New.c_str (), &Stat) == 0)	// FatFs: no replacing
	{
		return false;
	}

	return ::rename (Old.c_str (), New.c_str ()) == 0;
}

bool SDClass::remove (const char *filepath)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	std::string Host;

	// files or empty directories, as f_unlink()
	return    m_bMounted && HostPath (filepath, &Host) && Host != s_Root
	       && ::remove (Host.c_str ()) == 0;
}

bool SDClass::rmdir (const char *filepath)
{
	return remove (filepath);
}

static const uint64_t MinCardSize = 2ULL << 30;
static const uint64_t MaxCardSize = 1ULL << 40;
static const uint32_t ClusterBlocks = 64;	// 32 KB clusters, as a FAT32 card's

// the file system's size and use, the size limited to 2 GB .. 1 TB
static bool CardSpace (uint64_t *pTotal, uint64_t *pUsed)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	struct statvfs Info;
	if (!SD.mediaPresent () || statvfs (s_Root.c_str (), &Info) != 0)
	{
		return false;
	}

	uint64_t nTotal = (uint64_t) Info.f_blocks * Info.f_frsize;
	uint64_t nUsed = (uint64_t) (Info.f_blocks - Info.f_bfree) * Info.f_frsize;
	*pTotal = std::min (std::max (nTotal, MinCardSize), MaxCardSize);
	*pUsed = std::min (nUsed, *pTotal);

	return true;
}

uint64_t SDClass::totalSize (void)
{
	uint64_t nTotal, nUsed;

	return CardSpace (&nTotal, &nUsed) ? nTotal : 0;
}

uint64_t SDClass::usedSize (void)
{
	uint64_t nTotal, nUsed;

	return CardSpace (&nTotal, &nUsed) ? nUsed : 0;
}

uint32_t SdVolume::blocksPerCluster (void) const
{
	return SD.mediaPresent () ? ClusterBlocks : 0;
}

uint32_t SdVolume::clusterCount (void) const
{
	return SD.totalSize () / (ClusterBlocks * 512);
}

uint8_t SdVolume::fatType (void) const
{
	return SD.mediaPresent () ? 32 : 0;
}

SdVolume volume;

bool SdFat::chdir (const char *path)
{
	std::lock_guard<std::recursive_mutex> Lock (s_Lock);

	std::string Host, Card;
	struct stat Stat;
	if (   !SD.mediaPresent () || !HostPath (path, &Host, &Card)
	    || stat (Host.c_str (), &Stat) != 0 || !S_ISDIR (Stat.st_mode))
	{
		return false;
	}

	s_Cwd = Card;

	return true;
}

SDClass SD;

// ---- SdFile ------------------------------------------------------------------

SdFile::SdFile (void)
:	m_pFIL (nullptr),
	m_bOpen (false)
{
}

SdFile::~SdFile (void)
{
	close ();
}

bool SdFile::open (const char *path, int oflag)
{
	close ();

	std::string Host;
	{
		std::lock_guard<std::recursive_mutex> Lock (s_Lock);
		if (!SD.mediaPresent () || !HostPath (path, &Host))
		{
			return false;
		}
	}

	struct stat Stat;
	if (stat (Host.c_str (), &Stat) == 0 && S_ISDIR (Stat.st_mode))
	{
		return false;
	}

	FILE *pStream;
	if (oflag & (O_WRONLY | O_RDWR))
	{
		if ((oflag & O_CREAT) && (oflag & O_TRUNC))
		{
			pStream = fopen (Host.c_str (), "w+b");
		}
		else
		{
			pStream = fopen (Host.c_str (), "r+b");
			if (!pStream && errno == ENOENT && (oflag & O_CREAT))
			{
				pStream = fopen (Host.c_str (), "w+b");
			}
		}
	}
	else
	{
		pStream = fopen (Host.c_str (), "rb");
	}

	if (!pStream)
	{
		return false;
	}

	if (oflag & (O_AT_END | O_APPEND))
	{
		fseeko (pStream, 0, SEEK_END);
	}

	m_pFIL = pStream;
	m_bOpen = true;

	return true;
}

bool SdFile::close (void)
{
	if (!m_bOpen)
	{
		return false;
	}

	m_bOpen = false;
	int nResult = fclose ((FILE *) m_pFIL);
	m_pFIL = nullptr;

	return nResult == 0;
}

int SdFile::read (void)
{
	if (!m_bOpen)
	{
		return -1;
	}

	int c = getc ((FILE *) m_pFIL);

	return c == EOF ? -1 : c;
}

int SdFile::read (void *buf, size_t nbyte)
{
	if (!m_bOpen)
	{
		return -1;
	}

	size_t nRead = fread (buf, 1, nbyte, (FILE *) m_pFIL);

	return nRead == 0 && ferror ((FILE *) m_pFIL) ? -1 : (int) nRead;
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
	return m_bOpen ? (uint32_t) ftello ((FILE *) m_pFIL) : 0;
}

uint32_t SdFile::fileSize (void)
{
	struct stat Stat;
	if (!m_bOpen)
	{
		return 0;
	}
	fflush ((FILE *) m_pFIL);

	return fstat (fileno ((FILE *) m_pFIL), &Stat) == 0 ? (uint32_t) Stat.st_size : 0;
}

bool SdFile::seekSet (uint32_t pos)
{
	return m_bOpen && fseeko ((FILE *) m_pFIL, pos, SEEK_SET) == 0;
}

bool SdFile::seekCur (int32_t offset)
{
	return seekSet (curPosition () + offset);
}

bool SdFile::seekEnd (int32_t offset)
{
	return seekSet (fileSize () + offset);
}
