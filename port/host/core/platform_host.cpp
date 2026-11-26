//
// platform_host.cpp
//
// Linux host implementation of teensyaudio_platform.h: the cross-core lock of
// platform_circle.cpp between threads ("cores", see CMultiCoreSupport).
// AUDIO_LOCK_IRQOFF only takes the lock, there are no interrupts to mask.
//
#include "teensyaudio_platform.h"
#include <circle/multicore.h>
#include <circle/types.h>
#include <assert.h>
#include <sched.h>
#include <time.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static const unsigned NoOwner = 0xFF;

static volatile unsigned s_nOwner = NoOwner;
static volatile unsigned s_nFlags = 0;		// only touched by the owner

// The audio thread holds the lock for a whole update_all() (a block, up to
// a few ms on a phone), so a waiter spins only briefly, then yields, then
// sleeps: spinning through a block cost the sketch thread (e.g. MDT's
// ag_drain_midi_out() in every loop()) about as much CPU as the rendering.
static inline void Acquire (unsigned nCore)
{
	unsigned nExpected;
	unsigned nSpins = 0;
	do
	{
		nExpected = NoOwner;

		++nSpins;
		if (nSpins > 200)
		{
			static const timespec Pause = {0, 20000};	// 20 us
			nanosleep (&Pause, nullptr);
		}
		else if (nSpins > 100)
		{
			sched_yield ();		// the owner may be preempted
		}
	}
	while (   __atomic_load_n (&s_nOwner, __ATOMIC_RELAXED) != NoOwner
	       || !__atomic_compare_exchange_n (&s_nOwner, &nExpected, nCore, TRUE,
						__ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
}

static inline void Release (void)
{
	__atomic_store_n (&s_nOwner, NoOwner, __ATOMIC_RELEASE);
}

// the host's render thread, before a block: the lock free (or its own) within
// nMaxUs; false: another thread holds it longer (MDT's AudioNoInterrupts()
// around SD reads while loading), then the block is skipped instead of
// blocking the audio server (the Teensy's audio interrupt doesn't run then
// either)
bool audio_lock_wait_free (unsigned nMaxUs)
{
	const unsigned nCore = CMultiCoreSupport::ThisCore ();
	timespec Start;
	clock_gettime (CLOCK_MONOTONIC, &Start);
	for (unsigned i = 0; ; i++)
	{
		const unsigned nOwner = __atomic_load_n (&s_nOwner, __ATOMIC_RELAXED);
		if (nOwner == NoOwner || nOwner == nCore)
		{
			return true;
		}
		if ((i & 31) == 31)
		{
			timespec Now;
			clock_gettime (CLOCK_MONOTONIC, &Now);
			const long nUs = (Now.tv_sec - Start.tv_sec) * 1000000L + (Now.tv_nsec - Start.tv_nsec) / 1000;
			if (nUs >= (long) nMaxUs)
			{
				return false;
			}
			sched_yield ();
		}
	}
}

// lock holds of the other threads (not the render thread, core 1) longer than
// the render thread waits (audio_lock_wait_free()), per caller of
// audio_lock_set(): control command "locktrace" (audio_lock_trace())
static const unsigned TraceRenderCore = 1;
static long s_nTraceMinUs = 500;			// "locktrace min US"
static uint64_t s_nHoldStartNs;			// set and read by the owner
static void *s_pHoldCaller;
static unsigned s_nHoldFlags;
static struct TTrace { void *pCaller; unsigned nCount, nFlags; long nMaxUs, nTotalUs; } s_Trace[32];

static inline uint64_t NowNs (void)
{
	timespec Now;
	clock_gettime (CLOCK_MONOTONIC, &Now);
	return (uint64_t) Now.tv_sec * 1000000000ULL + Now.tv_nsec;
}

static void TraceHold (void)		// the owner, before it releases
{
	const long nUs = (long) ((NowNs () - s_nHoldStartNs) / 1000);
	if (nUs < s_nTraceMinUs)
	{
		return;
	}
	for (TTrace &Entry : s_Trace)
	{
		if (Entry.pCaller == s_pHoldCaller || Entry.pCaller == nullptr)
		{
			Entry.pCaller = s_pHoldCaller;
			Entry.nCount++;
			Entry.nFlags |= s_nHoldFlags;
			Entry.nTotalUs += nUs;
			if (nUs > Entry.nMaxUs)
			{
				Entry.nMaxUs = nUs;
			}
			return;
		}
	}
}

void audio_lock_trace_min (long nUs)
{
	s_nTraceMinUs = nUs;
}

void audio_lock_trace (char *pText, size_t nSize, bool bClear)
{
	size_t nUsed = snprintf (pText, nSize, "holds > %ld us (count, max us, total us, flags, caller):", s_nTraceMinUs);
	for (TTrace &Entry : s_Trace)
	{
		if (Entry.pCaller == nullptr || nUsed >= nSize)
		{
			break;
		}
		Dl_info Info = {};
		dladdr (Entry.pCaller, &Info);
		const char *pFile = Info.dli_fname ? strrchr (Info.dli_fname, '/') : nullptr;
		nUsed += snprintf (pText + nUsed, nSize - nUsed, "\n%u %ld %ld 0x%x %s+0x%lx %s", Entry.nCount, Entry.nMaxUs,
				   Entry.nTotalUs, Entry.nFlags, pFile ? pFile + 1 : "?",
				   (unsigned long) ((uintptr_t) Entry.pCaller - (uintptr_t) Info.dli_fbase),
				   Info.dli_sname ? Info.dli_sname : "");
	}
	if (bClear)
	{
		for (TTrace &Entry : s_Trace)
		{
			Entry = TTrace {};
		}
	}
}

void audio_lock_set (unsigned nFlag)
{
	unsigned nCore = CMultiCoreSupport::ThisCore ();

	if (__atomic_load_n (&s_nOwner, __ATOMIC_ACQUIRE) != nCore)
	{
		Acquire (nCore);
		assert (s_nFlags == 0);
		if (nCore != TraceRenderCore)
		{
			s_nHoldStartNs = NowNs ();
			s_pHoldCaller = __builtin_return_address (0);
			s_nHoldFlags = 0;
		}
	}

	s_nFlags |= nFlag;
	s_nHoldFlags |= nFlag;
}

void audio_lock_clear (unsigned nFlag)
{
	if (__atomic_load_n (&s_nOwner, __ATOMIC_RELAXED) != CMultiCoreSupport::ThisCore ())
	{
		return;		// e.g. AudioInterrupts() without AudioNoInterrupts()
	}

	if (!(s_nFlags & nFlag))
	{
		return;
	}

	s_nFlags &= ~nFlag;

	if (s_nFlags == 0)
	{
		if (CMultiCoreSupport::ThisCore () != TraceRenderCore)
		{
			TraceHold ();
		}
		Release ();
	}
}

unsigned audio_lock_flags (void)
{
	if (__atomic_load_n (&s_nOwner, __ATOMIC_ACQUIRE) != CMultiCoreSupport::ThisCore ())
	{
		return 0;
	}

	return s_nFlags;
}

uint64_t audio_cycle_counter (void)
{
	timespec Now;
	clock_gettime (CLOCK_MONOTONIC, &Now);

	return (uint64_t) Now.tv_sec * 1000000000U + Now.tv_nsec;
}

uint32_t audio_cycle_counter_hz (void)
{
	return 1000000000U;
}
