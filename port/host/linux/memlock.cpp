//
// memlock.cpp
//
// See memlock.h.
//
#include "memlock.h"
#include "hostapp.h"
#include "hostaudio.h"
#include "Arduino.h"
#include <circle/logger.h>
#include <link.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#ifndef MCL_ONFAULT
#define MCL_ONFAULT		4		// Linux 4.4
#endif
#ifndef MADV_POPULATE_READ
#define MADV_POPULATE_READ	22		// Linux 5.14
#define MADV_POPULATE_WRITE	23
#endif

LOGMODULE ("memlock");

namespace {

const uintptr_t StackPrefault = 256 * 1024;	// of each audio thread's stack
const size_t ExtmemMin = 64 * 1024;		// "PSRAM" allocations followed from this size on
const uintptr_t LockChunk = 64 * 1024;		// mlock() steps, to fill a limit
const uint64_t Headroom = 256ULL << 20;	// mlockall() with a limit: >= 2 * VmSize + Headroom
const uint64_t Reserve = 512 * 1024;		// of a limit (at most 1/16), for the audio server's
						// client library (PipeWire, JACK mlock() buffers)

enum TMode { ModeOff, ModePending, ModeAll, ModeOwn };

struct TRange
{
	uintptr_t nLow, nHigh;
	bool bWrite;
};

std::mutex s_Lock;				// constant initialised, as the pointers below
TMode s_Mode = ModeOff;
uintptr_t s_nPage = 4096;
bool s_bNoPopulate = false;			// no MADV_POPULATE_* (kernel < 5.14): mlock()
bool s_bLimitNoted = false;			// ModeOwn: a later allocation didn't fit (logged)

// constructed on first use and never destroyed: the extmem handler may run
// in static constructors and destructors
std::vector<TRange> &Stacks (void)		{ static auto *p = new std::vector<TRange>; return *p; }
std::map<uintptr_t, size_t> &Extmem (void)	{ static auto *p = new std::map<uintptr_t, size_t>; return *p; }
std::vector<uintptr_t> &Before (void)		{ static auto *p = new std::vector<uintptr_t>; return *p; }

uintptr_t Down (uintptr_t n)	{ return n & ~(s_nPage - 1); }
uintptr_t Up (uintptr_t n)	{ return (n + s_nPage - 1) & ~(s_nPage - 1); }
unsigned long KB (uint64_t n)	{ return (unsigned long) ((n + 1023) / 1024); }

struct TMapping
{
	uintptr_t nLow, nHigh;
	char Perms[5];
	std::string Path;
};

std::vector<TMapping> ReadMaps (void)
{
	std::vector<TMapping> Maps;
	FILE *pFile = fopen ("/proc/self/maps", "r");
	if (!pFile)
	{
		return Maps;
	}

	char Line[4096];
	while (fgets (Line, sizeof Line, pFile))
	{
		TMapping Map;
		unsigned long nLow, nHigh;
		int nPath = 0;
		if (sscanf (Line, "%lx-%lx %4s %*s %*s %*s %n", &nLow, &nHigh, Map.Perms, &nPath) < 3)
		{
			continue;
		}
		Map.nLow = nLow;
		Map.nHigh = nHigh;
		Map.Path = nPath ? Line + nPath : "";
		while (!Map.Path.empty () && (Map.Path.back () == '\n' || Map.Path.back () == ' '))
		{
			Map.Path.pop_back ();
		}
		Maps.push_back (Map);
	}
	fclose (pFile);

	return Maps;
}

long ProcValue (const char *pFile, const char *pKey)		// kB, -1: not found
{
	FILE *pStatus = fopen (pFile, "r");
	if (!pStatus)
	{
		return -1;
	}

	long nValue = -1;
	size_t nKey = strlen (pKey);
	char Line[256];
	while (fgets (Line, sizeof Line, pStatus))
	{
		if (strncmp (Line, pKey, nKey) == 0 && Line[nKey] == ':')
		{
			nValue = strtol (Line + nKey + 1, nullptr, 10);
			break;
		}
	}
	fclose (pStatus);

	return nValue;
}

bool CanIgnoreLimit (void)		// CAP_IPC_LOCK (14) in CapEff
{
	FILE *pStatus = fopen ("/proc/self/status", "r");
	if (!pStatus)
	{
		return false;
	}

	bool bCap = false;
	char Line[256];
	while (fgets (Line, sizeof Line, pStatus))
	{
		if (strncmp (Line, "CapEff:", 7) == 0)
		{
			bCap = (strtoull (Line + 7, nullptr, 16) >> 14) & 1;
			break;
		}
	}
	fclose (pStatus);

	return bCap;
}

std::string LimitText (void)
{
	rlimit Limit;
	if (getrlimit (RLIMIT_MEMLOCK, &Limit) != 0)
	{
		return "?";
	}
	if (Limit.rlim_cur == RLIM_INFINITY)
	{
		return "unlimited";
	}

	char Text[32];
	snprintf (Text, sizeof Text, "%lu kB", KB (Limit.rlim_cur));

	return Text;
}

// resident and populated, without changing the data; also locked in ModeAll
// (MCL_ONFAULT) and, without MADV_POPULATE_*, by mlock() anyway
bool Populate (const TRange &Range)
{
	if (Range.nLow >= Range.nHigh)
	{
		return true;
	}
	if (!s_bNoPopulate)
	{
		if (madvise ((void *) Range.nLow, Range.nHigh - Range.nLow,
			     Range.bWrite ? MADV_POPULATE_WRITE : MADV_POPULATE_READ) == 0)
		{
			return true;
		}
		if (errno != EINVAL)
		{
			return false;
		}
		s_bNoPopulate = true;
	}

	return mlock ((void *) Range.nLow, Range.nHigh - Range.nLow) == 0;
}

// the main program's PT_LOAD segments
int AddSegments (dl_phdr_info *pInfo, size_t nSize, void *pParam)
{
	auto *pSegments = static_cast<std::vector<TRange> *> (pParam);
	for (unsigned i = 0; i < pInfo->dlpi_phnum; i++)
	{
		const ElfW(Phdr) &Header = pInfo->dlpi_phdr[i];
		if (Header.p_type == PT_LOAD && Header.p_memsz)
		{
			uintptr_t nStart = pInfo->dlpi_addr + Header.p_vaddr;
			pSegments->push_back ({Down (nStart), Up (nStart + Header.p_memsz), false});
		}
	}

	return 1;		// the first object is the program
}

struct TGroup
{
	const char *pName;
	std::vector<TRange> Ranges;
	uint64_t nDone = 0;		// bytes populated or locked
	uint64_t nFailed = 0;
	int nError = 0;			// errno of the first failure
};

// *pRanges without Others
void Subtract (std::vector<TRange> *pRanges, const std::vector<TRange> &Others)
{
	for (const TRange &Other : Others)
	{
		std::vector<TRange> Rest;
		for (const TRange &Range : *pRanges)
		{
			if (Other.nHigh <= Range.nLow || Other.nLow >= Range.nHigh)
			{
				Rest.push_back (Range);
				continue;
			}
			if (Range.nLow < Other.nLow)
			{
				Rest.push_back ({Range.nLow, Other.nLow, Range.bWrite});
			}
			if (Other.nHigh < Range.nHigh)
			{
				Rest.push_back ({Other.nHigh, Range.nHigh, Range.bWrite});
			}
		}
		pRanges->swap (Rest);
	}
}

// MDT's own memory, the most valuable for the audio path first
std::vector<TGroup> OwnMemory (bool bHeap)
{
	std::vector<TGroup> Groups (bHeap ? 6 : 5);
	Groups[0].pName = "audio stacks";
	Groups[0].Ranges = Stacks ();
	Groups[1].pName = "data+bss";
	Groups[2].pName = "code";
	Groups[3].pName = "const";
	Groups[4].pName = "PSRAM";
	for (const auto &Allocation : Extmem ())
	{
		Groups[4].Ranges.push_back ({Down (Allocation.first), Up (Allocation.first + Allocation.second), true});
	}

	std::vector<TRange> Segments;
	dl_iterate_phdr (AddSegments, &Segments);

	std::vector<TMapping> Maps = ReadMaps ();
	for (const TMapping &Map : Maps)
	{
		bool bProgram = false;
		for (const TRange &Segment : Segments)
		{
			uintptr_t nLow = Map.nLow > Segment.nLow ? Map.nLow : Segment.nLow;
			uintptr_t nHigh = Map.nHigh < Segment.nHigh ? Map.nHigh : Segment.nHigh;
			if (nLow >= nHigh)
			{
				continue;
			}
			bProgram = true;
			if (Map.Perms[0] != 'r')
			{
				continue;			// PROT_NONE
			}
			unsigned nGroup = Map.Perms[1] == 'w' ? 1 : Map.Perms[2] == 'x' ? 2 : 3;
			Groups[nGroup].Ranges.push_back ({nLow, nHigh, Map.Perms[1] == 'w'});
		}

		// the sketch's heap: the resident pages of the anonymous mappings
		// new since host_memlock_enable() (thread arenas, big blocks) and
		// of the brk() heap
		if (   !bHeap || bProgram || strcmp (Map.Perms, "rw-p") != 0
		    || !(Map.Path.empty () || Map.Path == "[heap]"))
		{
			continue;
		}
		if (Map.Path.empty ())
		{
			bool bOld = false;
			for (uintptr_t nOld : Before ())
			{
				bOld |= nOld == Map.nLow;
			}
			if (bOld)
			{
				continue;
			}
		}

		size_t nPages = (Map.nHigh - Map.nLow) / s_nPage;
		std::vector<unsigned char> Resident (nPages);
		if (mincore ((void *) Map.nLow, Map.nHigh - Map.nLow, Resident.data ()) != 0)
		{
			continue;
		}
		for (size_t i = 0; i < nPages; )
		{
			if (!(Resident[i] & 1))
			{
				i++;
				continue;
			}
			size_t j = i;
			while (j < nPages && (Resident[j] & 1))
			{
				j++;
			}
			Groups[5].Ranges.push_back ({Map.nLow + i * s_nPage, Map.nLow + j * s_nPage, true});
			i = j;
		}
	}
	if (bHeap)
	{
		Groups[5].pName = "heap";
		std::vector<TRange> Others = Groups[0].Ranges;		// counted there
		Others.insert (Others.end (), Groups[4].Ranges.begin (), Groups[4].Ranges.end ());
		Subtract (&Groups[5].Ranges, Others);
	}

	return Groups;
}

std::string ErrorText (int nError)
{
	if (nError == ENOMEM || nError == EAGAIN)
	{
		return "over RLIMIT_MEMLOCK " + LimitText () + " less a reserve";
	}
	if (nError == EPERM)
	{
		return "not permitted (RLIMIT_MEMLOCK " + LimitText () + ")";
	}

	return strerror (nError);
}

// what may be locked yet: the limit less VmLck and a reserve
uint64_t Budget (void)
{
	rlimit Limit;
	if (getrlimit (RLIMIT_MEMLOCK, &Limit) != 0 || Limit.rlim_cur == RLIM_INFINITY)
	{
		return ~0ULL;
	}

	const uint64_t nLocked = 1024ULL * ProcValue ("/proc/self/status", "VmLck");
	const uint64_t nReserve = Reserve < Limit.rlim_cur / 16 ? Reserve : Limit.rlim_cur / 16;

	return Limit.rlim_cur > nLocked + nReserve ? Limit.rlim_cur - nLocked - nReserve : 0;
}

// ModeOwn, a later range; bBudget: within the reserve (reads /proc with
// malloc(): not on an audio thread)
void LockOwnRange (const TRange &Range, const char *pWhat, bool bBudget)
{
	int nError = 0;
	if (bBudget && Range.nHigh - Range.nLow > Budget ())
	{
		nError = ENOMEM;
	}
	else if (mlock ((void *) Range.nLow, Range.nHigh - Range.nLow) != 0)
	{
		nError = errno;
	}
	if (nError && !s_bLimitNoted)
	{
		s_bLimitNoted = true;
		LOGWARN ("%s (%lu kB) not locked: %s (not logged again)", pWhat,
			 KB (Range.nHigh - Range.nLow), ErrorText (nError).c_str ());
	}
}

// the mapping with nAddress, from /proc/self/maps without malloc() (glibc's
// pthread_getattr_np() allocates, which costs an audio thread a malloc arena)
bool FindMapping (uintptr_t nAddress, uintptr_t *pLow, uintptr_t *pHigh)
{
	int hFile = open ("/proc/self/maps", O_RDONLY | O_CLOEXEC);
	if (hFile < 0)
	{
		return false;
	}

	bool bFound = false;
	char Buffer[1024];
	size_t nHave = 0;
	bool bSkip = false;				// the rest of an overlong line
	while (!bFound)
	{
		ssize_t nRead = read (hFile, Buffer + nHave, sizeof Buffer - 1 - nHave);
		if (nRead <= 0)
		{
			break;
		}
		nHave += nRead;
		Buffer[nHave] = '\0';

		char *pLine = Buffer;
		char *pEnd;
		while (!bFound && (pEnd = strchr (pLine, '\n')))
		{
			*pEnd = '\0';
			if (!bSkip)
			{
				char *pNext;
				uintptr_t nLow = strtoul (pLine, &pNext, 16);
				uintptr_t nHigh = *pNext == '-' ? strtoul (pNext + 1, nullptr, 16) : 0;
				if (nLow <= nAddress && nAddress < nHigh)
				{
					*pLow = nLow;
					*pHigh = nHigh;
					bFound = true;
				}
			}
			bSkip = false;
			pLine = pEnd + 1;
		}

		nHave -= pLine - Buffer;
		memmove (Buffer, pLine, nHave);
		if (nHave == sizeof Buffer - 1)		// no newline in the buffer
		{
			nHave = 0;
			bSkip = true;
		}
	}
	close (hFile);

	return bFound;
}

// the audio output's thread, on its first block
void ThreadHandler (void)
{
	uintptr_t nSP = (uintptr_t) __builtin_frame_address (0);
	uintptr_t nLow, nHigh;
	if (!FindMapping (nSP, &nLow, &nHigh))
	{
		return;
	}
	nHigh = Up (nSP);
	if (nHigh - nLow > StackPrefault)
	{
		nLow = nHigh - StackPrefault;
	}

	TRange Range {nLow, nHigh, true};
	std::lock_guard<std::mutex> Guard (s_Lock);
	Stacks ().push_back (Range);
	if (s_Mode == ModeOwn)
	{
		LockOwnRange (Range, "audio stack", false);
	}
	else
	{
		Populate (Range);
	}
}

void ExtmemHandler (void *pOld, void *pNew, size_t nSize)
{
	std::lock_guard<std::mutex> Guard (s_Lock);
	if (pOld)
	{
		Extmem ().erase ((uintptr_t) pOld);
	}
	if (!pNew || nSize < ExtmemMin)
	{
		return;
	}
	Extmem ()[(uintptr_t) pNew] = nSize;

	TRange Range {Down ((uintptr_t) pNew), Up ((uintptr_t) pNew + nSize), true};
	if (s_Mode == ModeAll)
	{
		Populate (Range);
	}
	else if (s_Mode == ModeOwn)
	{
		LockOwnRange (Range, "PSRAM allocation", true);
	}
}

uint64_t NowUs (void)
{
	timespec Time;
	clock_gettime (CLOCK_MONOTONIC, &Time);

	return Time.tv_sec * 1000000ULL + Time.tv_nsec / 1000;
}

// on the sketch's thread, after setup()
void SetupHandler (void)
{
	std::lock_guard<std::mutex> Guard (s_Lock);
	const uint64_t nStart = NowUs ();

	rlimit Limit;
	getrlimit (RLIMIT_MEMLOCK, &Limit);
	const long nVmSize = ProcValue ("/proc/self/status", "VmSize");
	std::string Reason;
	if (   CanIgnoreLimit () || Limit.rlim_cur == RLIM_INFINITY
	    || (nVmSize >= 0 && Limit.rlim_cur >= 2 * 1024ULL * nVmSize + Headroom))
	{
		if (mlockall (MCL_CURRENT | MCL_FUTURE | MCL_ONFAULT) == 0)
		{
			s_Mode = ModeAll;
		}
		else
		{
			int nError = errno;
			Reason = nError == EINVAL ? "mlockall(): no MCL_ONFAULT (Linux < 4.4)"
						  : "mlockall(): " + ErrorText (nError);
		}
	}
	else
	{
		char Text[128];
		snprintf (Text, sizeof Text, "RLIMIT_MEMLOCK %s < 2 * VmSize (%ld kB) + %lu MB",
			  LimitText ().c_str (), nVmSize, (unsigned long) (Headroom >> 20));
		Reason = Text;
	}
	if (s_Mode != ModeAll)
	{
		s_Mode = ModeOwn;
	}

	uint64_t nBudget = Budget ();		// ModeOwn: what may be locked

	std::vector<TGroup> Groups = OwnMemory (s_Mode == ModeOwn);
	std::string Done, Failed;
	for (TGroup &Group : Groups)
	{
		for (const TRange &Range : Group.Ranges)
		{
			// ModeOwn: in chunks, to fill the limit (already locked pages,
			// e.g. PSRAM in the heap, don't count again)
			const uintptr_t nChunk = s_Mode == ModeAll ? Range.nHigh - Range.nLow : LockChunk;
			for (uintptr_t nLow = Range.nLow; nLow < Range.nHigh; nLow += nChunk)
			{
				TRange Part {nLow, Range.nHigh - nLow > nChunk ? nLow + nChunk : Range.nHigh,
					     Range.bWrite};
				if (   s_Mode == ModeOwn && Part.nHigh - Part.nLow > nBudget
				    && Down (nBudget) > 0)		// the rest of the budget
				{
					Group.nFailed += Part.nHigh - Part.nLow - Down (nBudget);
					Group.nError = Group.nError ? Group.nError : ENOMEM;
					Part.nHigh = Part.nLow + Down (nBudget);
				}
				const uint64_t nSize = Part.nHigh - Part.nLow;
				bool bOK;
				if (s_Mode == ModeAll)
				{
					bOK = Populate (Part);
				}
				else if (nSize > nBudget)
				{
					bOK = false;
					errno = ENOMEM;
				}
				else if ((bOK = mlock ((void *) Part.nLow, nSize) == 0))
				{
					nBudget -= nSize;
				}
				if (bOK)
				{
					Group.nDone += nSize;
				}
				else
				{
					Group.nError = Group.nError ? Group.nError : errno;
					Group.nFailed += nSize;
				}
			}
		}

		char Text[160];
		snprintf (Text, sizeof Text, "%s%s %lu kB", Done.empty () ? "" : ", ", Group.pName,
			  KB (Group.nDone));
		Done += Text;
		if (Group.nFailed)
		{
			snprintf (Text, sizeof Text, "%s%s %lu kB (%s)", Failed.empty () ? "" : ", ",
				  Group.pName, KB (Group.nFailed),
				  s_Mode == ModeAll ? strerror (Group.nError) : ErrorText (Group.nError).c_str ());
			Failed += Text;
		}
	}

	const unsigned nMs = (unsigned) ((NowUs () - nStart + 500) / 1000);
	const long nLocked = ProcValue ("/proc/self/smaps_rollup", "Locked");
	const long nVmLck = ProcValue ("/proc/self/status", "VmLck");
	const long nRSS = ProcValue ("/proc/self/status", "VmRSS");
	if (s_Mode == ModeAll)
	{
		LOGNOTE ("mlockall (current, future, on fault), RLIMIT_MEMLOCK %s; populated: %s (%u ms)",
			 LimitText ().c_str (), Done.c_str (), nMs);
	}
	else
	{
		LOGNOTE ("No mlockall: %s", Reason.c_str ());
		LOGNOTE ("mlock() of MDT's own memory: %s (%u ms)", Done.c_str (), nMs);
	}
	if (!Failed.empty ())
	{
		LOGWARN ("Not %s: %s", s_Mode == ModeAll ? "populated" : "locked", Failed.c_str ());
	}
	LOGNOTE ("Locked resident %ld kB (PSS) of VmRSS %ld kB, VmLck %ld kB", nLocked, nRSS, nVmLck);
}

// installs the extmem handler before the static constructors of MDT (which
// may allocate "PSRAM"); it only records until host_memlock_enable()
__attribute__ ((constructor (101))) void EarlyInit (void)
{
	long nPage = sysconf (_SC_PAGESIZE);
	if (nPage > 0)
	{
		s_nPage = nPage;
	}
	arduino_set_extmem_handler (ExtmemHandler);
}

}	// namespace

void host_memlock_enable (bool bEnable)
{
	if (!bEnable)
	{
		arduino_set_extmem_handler (nullptr);
		std::lock_guard<std::mutex> Guard (s_Lock);
		Extmem ().clear ();
		LOGNOTE ("Memory not locked (--no-mlock or MDT_MLOCK=0)");

		return;
	}

	{
		std::lock_guard<std::mutex> Guard (s_Lock);
		s_Mode = ModePending;
		Stacks ().reserve (16);		// no malloc() on the audio threads (a glibc arena each)
		for (const TMapping &Map : ReadMaps ())
		{
			if (Map.Path.empty ())
			{
				Before ().push_back (Map.nLow);
			}
		}
	}
	CHostAudio::SetThreadHandler (ThreadHandler);
	host_app_set_setup_handler (SetupHandler);
}
