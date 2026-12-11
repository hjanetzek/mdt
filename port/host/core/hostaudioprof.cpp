//
// hostaudioprof.cpp
//
// Test aid "audioprof" of the host builds (see hostaudio.h): the time of each
// AudioStream object's update() over a measurement window (mean, max), of the
// whole block (update_all() and the output's block hand-over) and of the
// output's period (RenderResampled(): the resampler, without the blocks it
// renders). ProfileDump() lists the objects in update order with their C++
// type, a name and their connections:
//   - name: the global the object is (e.g. master_mixer_r, reverb,
//     microsynth_waveform[1]) or that points to it (e.g. MicroDexed[0] for a
//     heap object), from the executable's symbol table; "-" if neither
//   - the graph: "> DST:IN" per connection from its outputs
// tools/audioprof.py groups the objects (instruments, effects, mixers).
// ProfileTrace() / ProfileFirst(): the latency through the graph: from the
// trace on (while profiling), the block in which each object's inputs and
// outputs first changed (a hash of the samples against the block before; DC
// and silence don't change) (e.g. a note to Dexed: MicroDexed[0] out at
// block 5, i2s1 in at block 6: 1 block in the graph).
//
#include "hostaudio.h"
#include "Audio.h"
#include <cxxabi.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <map>
#include <typeinfo>
#include <vector>

volatile bool CHostAudio::s_bProfile = false;

namespace {

const unsigned MaxObjects = 1024;

struct TObjectStat
{
	AudioStream *pObject;		// at this position of the update list
	uint64_t nCount;		// updates while active
	uint64_t nSumNs;
	uint64_t nMaxNs;
	unsigned nFirstIn;		// trace: block of the first change of its inputs (0: none)
	unsigned nFirstOut;		// trace: ... outputs
	uint32_t nInHash, nOutHash;	// trace: of the last block
};

struct TSum
{
	uint64_t nCount, nSumNs, nMaxNs;

	void Add (uint64_t nNs)
	{
		nCount++;
		nSumNs += nNs;
		if (nNs > nMaxNs)
		{
			nMaxNs = nNs;
		}
	}
};

TObjectStat s_Objects[MaxObjects];
unsigned s_nObjects;			// seen in the update list
TSum s_UpdateAll;			// UpdateAllProfiled() (incl. the timing)
TSum s_ObjectSum;			// per block, the sum of the objects' times
TSum s_Block;				// RenderBlock()
TSum s_Period;				// RenderResampled()
TSum s_Resampler;			// RenderResampled() without RenderBlock()
uint64_t s_nPeriodFrames;
uint64_t s_nPeriodBlockNs;		// RenderBlock() time in the current period
uint64_t s_nStartNs, s_nStopNs;
unsigned s_nPeriod, s_nRate;
volatile bool s_bTrace;			// ProfileTrace() on
unsigned s_nTraceBlock;			// blocks since ProfileTrace()

// a hash of a block's samples (null: no block), to see a signal change
inline uint32_t Hash (uint32_t nHash, const audio_block_t *pBlock)
{
	if (pBlock)
	{
		for (unsigned i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
		{
			nHash = (nHash ^ (uint16_t) pBlock->data[i]) * 16777619u;	// FNV-1a
		}
	}

	return (nHash ^ (pBlock != nullptr)) * 16777619u;
}

// a block of the trace: the first change of the hash after the first block
inline void TraceChange (unsigned *pFirst, uint32_t *pLast, uint32_t nHash)
{
	if (s_nTraceBlock > 1 && nHash != *pLast && !*pFirst)
	{
		*pFirst = s_nTraceBlock;
	}
	*pLast = nHash;
}

inline uint64_t Now (void)
{
	return audio_cycle_counter ();	// CLOCK_MONOTONIC, ns (platform_host.cpp)
}

} // namespace

void CHostAudio::UpdateAllProfiled (void)
{
	audio_lock_set (AUDIO_LOCK_UPDATE);

	AudioStream::update_order ();		// as update_all(), outside the times
	// one more update for the synths' silence skipping, as update_all()
	__atomic_store_n (&AudioStream::silence_updates, AudioStream::silence_updates + 1, __ATOMIC_RELAXED);

	uint64_t nTotal = Now ();
	uint64_t nObjects = 0;
	const bool bTrace = s_bTrace;
	if (bTrace)
	{
		s_nTraceBlock++;
	}
	unsigned i = 0;
	for (AudioStream *p = AudioStream::first_update; p; p = p->next_update, i++)
	{
		if (!p->active)
		{
			continue;
		}

		TObjectStat *pStat = nullptr;
		if (i < MaxObjects)
		{
			pStat = &s_Objects[i];
			if (pStat->pObject != p)	// the list changed
			{
				*pStat = TObjectStat {p, 0, 0, 0, 0, 0, 0, 0};
			}
		}
		if (bTrace && pStat)
		{
			uint32_t nHash = 2166136261u;
			for (unsigned j = 0; j < p->num_inputs; j++)
			{
				nHash = Hash (nHash, p->inputQueue[j]);
			}
			TraceChange (&pStat->nFirstIn, &pStat->nInHash, nHash);
		}

		uint64_t nStart = Now ();
		p->update ();
		uint64_t nNs = Now () - nStart;
		nObjects += nNs;

		if (bTrace && pStat)
		{
			// what it sent waits in its destinations' input queues
			uint32_t nHash = 2166136261u;
			for (AudioConnection *c = p->destination_list; c; c = c->next_dest)
			{
				if (c->isConnected && c->dst)
				{
					nHash = Hash (nHash, c->dst->inputQueue[c->dest_index]);
				}
			}
			TraceChange (&pStat->nFirstOut, &pStat->nOutHash, nHash);
		}

		uint64_t nCycles = nNs >> AUDIO_CYCLES_SHIFT;	// as update_all()
		if (nCycles > 0xFFFFFFFFu) nCycles = 0xFFFFFFFFu;
		p->cpu_cycles = nCycles;
		if (nCycles > p->cpu_cycles_max) p->cpu_cycles_max = nCycles;

		if (pStat)
		{
			pStat->nCount++;
			pStat->nSumNs += nNs;
			if (nNs > pStat->nMaxNs)
			{
				pStat->nMaxNs = nNs;
			}
		}
	}
	if (i > s_nObjects)
	{
		s_nObjects = i < MaxObjects ? i : MaxObjects;
	}

	nTotal = Now () - nTotal;
	s_UpdateAll.Add (nTotal);
	s_ObjectSum.Add (nObjects);

	uint64_t nCycles = nTotal >> AUDIO_CYCLES_SHIFT;
	if (nCycles > 0xFFFFFFFFu) nCycles = 0xFFFFFFFFu;
	AudioStream::cpu_cycles_total = nCycles;
	if (nCycles > AudioStream::cpu_cycles_total_max)
		AudioStream::cpu_cycles_total_max = nCycles;

	audio_lock_clear (AUDIO_LOCK_UPDATE);
}

void CHostAudio::ProfileBlock (uint64_t nStart)
{
	uint64_t nNs = Now () - nStart;
	s_Block.Add (nNs);
	s_nPeriodBlockNs += nNs;
}

void CHostAudio::ProfilePeriod (uint64_t nStart, unsigned nFrames)
{
	uint64_t nNs = Now () - nStart;
	s_Period.Add (nNs);
	s_Resampler.Add (nNs > s_nPeriodBlockNs ? nNs - s_nPeriodBlockNs : 0);
	s_nPeriodBlockNs = 0;
	s_nPeriodFrames += nFrames;
}

void CHostAudio::ProfileStart (unsigned nPeriod, unsigned nRate)
{
	s_bProfile = false;
	s_bTrace = false;
	usleep (20000);			// a running block is done (racy test aid)

	memset (s_Objects, 0, sizeof s_Objects);
	s_nObjects = 0;
	s_UpdateAll = s_ObjectSum = s_Block = s_Period = s_Resampler = TSum {0, 0, 0};
	s_nPeriodFrames = s_nPeriodBlockNs = 0;
	s_nPeriod = nPeriod;
	s_nRate = nRate;

	if (!nPeriod || !nRate)
	{
		nPeriod = m_nNullPeriodDefault;		// SetNullPeriod()
		nRate = m_nNullRateDefault;
	}
	m_nNullRate = nRate;
	m_nNullPeriod = nPeriod;	// the null output only

	s_nStartNs = Now ();
	s_nStopNs = 0;
	s_bProfile = true;
}

void CHostAudio::ProfileTrace (void)
{
	s_bTrace = false;
	audio_lock_set (AUDIO_LOCK_UPDATE);
	for (unsigned i = 0; i < MaxObjects; i++)
	{
		s_Objects[i].nFirstIn = s_Objects[i].nFirstOut = 0;
		s_Objects[i].nInHash = s_Objects[i].nOutHash = 0;
	}
	s_nTraceBlock = 0;
	s_bTrace = true;
	audio_lock_clear (AUDIO_LOCK_UPDATE);
}

void CHostAudio::ProfileStop (void)
{
	if (s_bProfile)
	{
		s_bProfile = false;
		s_nStopNs = Now ();
	}
	m_nNullRate = m_nNullRateDefault;
	m_nNullPeriod = m_nNullPeriodDefault;	// SetNullPeriod()
}

namespace {

struct TSymbol
{
	uintptr_t nAddress;
	size_t nSize;
	std::string Name;
};

int FindBase (dl_phdr_info *pInfo, size_t nSize, void *pParam)
{
	*(uintptr_t *) pParam = pInfo->dlpi_addr;	// the first one: the executable

	return 1;
}

// the data objects of the executable's symbol table (needs an unstripped binary)
std::vector<TSymbol> ReadSymbols (void)
{
	std::vector<TSymbol> Symbols;

	int fd = open ("/proc/self/exe", O_RDONLY);
	if (fd < 0)
	{
		return Symbols;
	}
	struct stat Stat;
	if (fstat (fd, &Stat) != 0 || (size_t) Stat.st_size < sizeof (ElfW(Ehdr)))
	{
		close (fd);
		return Symbols;
	}
	const uint8_t *pFile = (const uint8_t *) mmap (nullptr, Stat.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close (fd);
	if (pFile == MAP_FAILED)
	{
		return Symbols;
	}

	uintptr_t nBase = 0;
	dl_iterate_phdr (FindBase, &nBase);

	const ElfW(Ehdr) *pHeader = (const ElfW(Ehdr) *) pFile;
	const ElfW(Shdr) *pSections = (const ElfW(Shdr) *) (pFile + pHeader->e_shoff);
	for (unsigned i = 0; i < pHeader->e_shnum; i++)
	{
		if (pSections[i].sh_type != SHT_SYMTAB)
		{
			continue;
		}
		const ElfW(Sym) *pSym = (const ElfW(Sym) *) (pFile + pSections[i].sh_offset);
		const unsigned nSyms = pSections[i].sh_size / sizeof (ElfW(Sym));
		const char *pStrings = (const char *) (pFile + pSections[pSections[i].sh_link].sh_offset);
		for (unsigned j = 0; j < nSyms; j++)
		{
			if (   (pSym[j].st_info & 0xF) != STT_OBJECT
			    || pSym[j].st_size == 0 || pSym[j].st_shndx == SHN_UNDEF)
			{
				continue;
			}
			std::string Name = pStrings + pSym[j].st_name;
			int nStatus;
			char *pDemangled = abi::__cxa_demangle (Name.c_str (), nullptr, nullptr, &nStatus);
			if (pDemangled)
			{
				Name = pDemangled;
				free (pDemangled);
			}
			Symbols.push_back ({nBase + (uintptr_t) pSym[j].st_value, (size_t) pSym[j].st_size, Name});
		}
	}

	munmap ((void *) pFile, Stat.st_size);

	std::sort (Symbols.begin (), Symbols.end (),
		   [] (const TSymbol &a, const TSymbol &b) { return a.nAddress < b.nAddress; });

	return Symbols;
}

std::string TypeName (const AudioStream *pObject)
{
	const char *pMangled = typeid (*pObject).name ();
	int nStatus;
	char *pDemangled = abi::__cxa_demangle (pMangled, nullptr, nullptr, &nStatus);
	std::string Name = pDemangled ? pDemangled : pMangled;
	free (pDemangled);
	Name.erase (std::remove (Name.begin (), Name.end (), ' '), Name.end ());

	return Name;
}

// names of the objects: the global they are in (with the index of an array
// or the offset in a struct), else the global (array) pointing to them
std::map<const AudioStream *, std::string> NameObjects (const std::vector<AudioStream *> &rObjects)
{
	std::map<const AudioStream *, std::string> Names;
	std::vector<TSymbol> Symbols = ReadSymbols ();

	// objects in globals
	std::map<size_t, std::vector<const AudioStream *>> InSymbol;	// symbol index -> objects
	for (const AudioStream *p : rObjects)
	{
		uintptr_t nAddress = (uintptr_t) p;
		auto it = std::upper_bound (Symbols.begin (), Symbols.end (), nAddress,
					    [] (uintptr_t a, const TSymbol &s) { return a < s.nAddress; });
		if (it == Symbols.begin ())
		{
			continue;
		}
		--it;
		if (nAddress < it->nAddress + it->nSize)
		{
			InSymbol[it - Symbols.begin ()].push_back (p);
		}
	}
	for (auto &rEntry : InSymbol)
	{
		const TSymbol &rSym = Symbols[rEntry.first];
		std::vector<const AudioStream *> &rIn = rEntry.second;
		std::sort (rIn.begin (), rIn.end ());
		// an array of objects of one type: an index from the stride
		bool bArray = rIn.size () > 1;
		uintptr_t nStride = bArray ? (uintptr_t) rIn[1] - (uintptr_t) rIn[0] : 0;
		for (size_t i = 1; bArray && i < rIn.size (); i++)
		{
			bArray =    (uintptr_t) rIn[i] - (uintptr_t) rIn[i-1] == nStride
				 && typeid (*rIn[i]) == typeid (*rIn[0]);
		}
		for (const AudioStream *p : rIn)
		{
			uintptr_t nOffset = (uintptr_t) p - rSym.nAddress;
			char Suffix[32] = "";
			if (bArray && nOffset % nStride == 0)
			{
				snprintf (Suffix, sizeof Suffix, "[%u]", (unsigned) (nOffset / nStride));
			}
			else if (nOffset != 0 || rIn.size () > 1)
			{
				snprintf (Suffix, sizeof Suffix, "+%u", (unsigned) nOffset);
			}
			Names[p] = rSym.Name + Suffix;
			std::replace (Names[p].begin (), Names[p].end (), ' ', '_');
		}
	}

	// heap objects: globals pointing to them: arrays of pointers to objects
	// first, then single pointers, then other globals (no objects in them)
	std::map<uintptr_t, const AudioStream *> Heap, All;
	for (const AudioStream *p : rObjects)
	{
		All[(uintptr_t) p] = p;
		if (Names.find (p) == Names.end ())
		{
			Heap[(uintptr_t) p] = p;
		}
	}
	for (int nPass = 0; nPass < 3 && !Heap.empty (); nPass++)
	{
		for (size_t nSym = 0; nSym < Symbols.size (); nSym++)
		{
			const TSymbol &rSym = Symbols[nSym];
			const size_t nWords = rSym.nSize / sizeof (uintptr_t);
			if (   rSym.nAddress == (uintptr_t) s_Objects	// ours
			    || rSym.nAddress % sizeof (uintptr_t) != 0 || rSym.nSize > 65536
			    || nWords == 0 || InSymbol.count (nSym))
			{
				continue;
			}
			const uintptr_t *pWords = (const uintptr_t *) rSym.nAddress;
			bool bPointers = nWords > 1;
			for (size_t i = 0; bPointers && i < nWords; i++)
			{
				bPointers = pWords[i] == 0 || All.count (pWords[i]);
			}
			if (   (nPass == 0 && !bPointers)
			    || (nPass == 1 && nWords != 1)
			    || (nPass == 2 && (bPointers || nWords == 1)))
			{
				continue;
			}
			for (size_t i = 0; i < nWords; i++)
			{
				auto it = Heap.find (pWords[i]);
				if (it == Heap.end ())
				{
					continue;
				}
				char Suffix[32] = "";
				if (nPass == 0)
				{
					snprintf (Suffix, sizeof Suffix, "[%u]", (unsigned) i);
				}
				else if (nPass == 2)
				{
					snprintf (Suffix, sizeof Suffix, "+%u", (unsigned) (i * sizeof (uintptr_t)));
				}
				std::string &rName = Names[it->second] = "*" + rSym.Name + Suffix;
				std::replace (rName.begin (), rName.end (), ' ', '_');
				Heap.erase (it);
			}
		}
	}

	return Names;
}

void AppendSum (std::string *pText, const char *pName, const TSum &rSum)
{
	char Line[160];
	snprintf (Line, sizeof Line, "%s n=%llu mean_ns=%.0f max_ns=%llu\n", pName,
		  (unsigned long long) rSum.nCount,
		  rSum.nCount ? (double) rSum.nSumNs / rSum.nCount : 0.0,
		  (unsigned long long) rSum.nMaxNs);
	*pText += Line;
}

} // namespace

std::string CHostAudio::ProfileDump (void)
{
	// the graph, as it is now (racy test aid: the sketch may (dis)connect)
	std::vector<AudioStream *> Objects;
	audio_lock_set (AUDIO_LOCK_UPDATE);
	AudioStream::update_order ();		// connections changed since the last block
	char Sort[160];
	const double fTickNs = 1e9 / audio_cycle_counter_hz ();
	snprintf (Sort, sizeof Sort, "sort n=%u last_ns=%.0f max_ns=%.0f feedback=%u\n",
		  (unsigned) AudioStream::update_order_sorts, AudioStream::update_order_cycles * fTickNs,
		  AudioStream::update_order_cycles_max * fTickNs, (unsigned) AudioStream::update_order_feedback);
	for (AudioStream *p = AudioStream::first_update; p; p = p->next_update)
	{
		Objects.push_back (p);
	}
	std::map<const AudioStream *, unsigned> Index;
	for (unsigned i = 0; i < Objects.size (); i++)
	{
		Index[Objects[i]] = i;
	}
	std::vector<std::string> Edges (Objects.size ());
	for (unsigned i = 0; i < Objects.size (); i++)
	{
		for (AudioConnection *c = Objects[i]->destination_list; c; c = c->next_dest)
		{
			if (!c->isConnected || !c->dst)
			{
				continue;
			}
			auto it = Index.find (c->dst);
			char Edge[48];
			snprintf (Edge, sizeof Edge, " >%u:%u:%u", (unsigned) c->src_index,
				  it != Index.end () ? it->second : 9999u, (unsigned) c->dest_index);
			Edges[i] += Edge;
		}
	}
	std::vector<bool> Active (Objects.size ());
	for (unsigned i = 0; i < Objects.size (); i++)
	{
		Active[i] = Objects[i]->active;
	}
	audio_lock_clear (AUDIO_LOCK_UPDATE);

	std::map<const AudioStream *, std::string> Names = NameObjects (Objects);

	std::string Text;
	char Line[256];
	uint64_t nEnd = s_nStopNs ? s_nStopNs : Now ();
	snprintf (Line, sizeof Line, "audioprof %s window_s=%.3f objects=%u block_ns=%.0f period=%u rate=%u\n",
		  s_bProfile ? "running" : "stopped", (nEnd - s_nStartNs) / 1e9,
		  (unsigned) Objects.size (), 1e9 * AUDIO_BLOCK_SAMPLES / SampleRate, s_nPeriod, s_nRate);
	Text += Line;
	AppendSum (&Text, "block", s_Block);
	AppendSum (&Text, "update_all", s_UpdateAll);
	AppendSum (&Text, "objects", s_ObjectSum);
	AppendSum (&Text, "period", s_Period);
	AppendSum (&Text, "resampler", s_Resampler);
	Text += Sort;
	snprintf (Line, sizeof Line, "period_frames %llu\n", (unsigned long long) s_nPeriodFrames);
	Text += Line;

	// IDX TYPE NAME ACTIVE N MEAN_NS MAX_NS >OUT:DST:IN ...
	for (unsigned i = 0; i < Objects.size (); i++)
	{
		const TObjectStat *pStat =    i < MaxObjects && s_Objects[i].pObject == Objects[i]
					   ? &s_Objects[i] : nullptr;
		auto itName = Names.find (Objects[i]);
		snprintf (Line, sizeof Line, "%u %s %s %u %llu %.0f %llu", i, TypeName (Objects[i]).c_str (),
			  itName != Names.end () ? itName->second.c_str () : "-", (unsigned) Active[i],
			  pStat ? (unsigned long long) pStat->nCount : 0ULL,
			  pStat && pStat->nCount ? (double) pStat->nSumNs / pStat->nCount : 0.0,
			  pStat ? (unsigned long long) pStat->nMaxNs : 0ULL);
		Text += Line;
		Text += Edges[i];
		Text += "\n";
	}

	return Text;
}

std::string CHostAudio::ProfileFirst (void)
{
	struct TFirst { AudioStream *pObject; unsigned nIn, nOut; };
	std::vector<TFirst> First;
	std::vector<AudioStream *> Objects;
	audio_lock_set (AUDIO_LOCK_UPDATE);
	const unsigned nBlocks = s_nTraceBlock;
	for (AudioStream *p = AudioStream::first_update; p; p = p->next_update)
	{
		Objects.push_back (p);
	}
	for (unsigned i = 0; i < MaxObjects; i++)
	{
		if (s_Objects[i].pObject && (s_Objects[i].nFirstIn || s_Objects[i].nFirstOut))
		{
			First.push_back ({s_Objects[i].pObject, s_Objects[i].nFirstIn, s_Objects[i].nFirstOut});
		}
	}
	audio_lock_clear (AUDIO_LOCK_UPDATE);

	auto Key = [] (const TFirst &r)
		{ return std::min (r.nIn ? r.nIn : ~0u, r.nOut ? r.nOut : ~0u); };
	std::stable_sort (First.begin (), First.end (),
			  [&Key] (const TFirst &a, const TFirst &b) { return Key (a) < Key (b); });

	std::map<const AudioStream *, std::string> Names = NameObjects (Objects);

	// NAME TYPE FIRST_IN FIRST_OUT (blocks from the trace on, 0: none)
	std::string Text;
	char Line[256];
	snprintf (Line, sizeof Line, "trace %s blocks=%u\n", s_bTrace ? "running" : "off", nBlocks);
	Text += Line;
	for (const TFirst &r : First)
	{
		auto itName = Names.find (r.pObject);
		snprintf (Line, sizeof Line, "%s %s %u %u\n",
			  itName != Names.end () ? itName->second.c_str () : "-",
			  TypeName (r.pObject).c_str (), r.nIn, r.nOut);
		Text += Line;
	}

	return Text;
}
