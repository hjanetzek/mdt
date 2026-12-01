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
#include <pthread.h>
#include <unistd.h>
#include <limits.h>
#include <sys/syscall.h>
#include <linux/futex.h>
#include <circle/logger.h>

LOGMODULE ("audio");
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

// multi-core rendering: during the parallel phase the render threads (the
// audio thread, the helpers) take this lock instead (teensyaudio_platform.h)
static volatile bool s_bParallel = false;
static volatile unsigned s_nPhaseLock = 0;
static thread_local bool t_bRenderThread = false;
static thread_local unsigned t_nPhaseFlags = 0;

static inline bool PhaseLockSet (unsigned nFlag)
{
	if (   !t_bRenderThread
	    || !__atomic_load_n (&s_bParallel, __ATOMIC_ACQUIRE))
	{
		return false;
	}

	if (nFlag != AUDIO_LOCK_IRQOFF)
	{
		static bool s_bWarned = false;
		if (!s_bWarned)
		{
			s_bWarned = true;	// AudioNoInterrupts() in an update(): taken as the render lock
			LOGWARN ("Lock flag %u in the parallel phase", nFlag);
		}
	}

	if (t_nPhaseFlags == 0)
	{
		while (__atomic_exchange_n (&s_nPhaseLock, 1, __ATOMIC_ACQUIRE))
		{
			while (__atomic_load_n (&s_nPhaseLock, __ATOMIC_RELAXED))
			{
				audio_cpu_relax ();
			}
		}
	}
	t_nPhaseFlags |= nFlag;

	return true;
}

static inline bool PhaseLockClear (unsigned nFlag)
{
	if (t_nPhaseFlags == 0)
	{
		return false;
	}

	t_nPhaseFlags &= ~nFlag;
	if (t_nPhaseFlags == 0)
	{
		__atomic_store_n (&s_nPhaseLock, 0, __ATOMIC_RELEASE);
	}

	return true;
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
	if (PhaseLockSet (nFlag))
	{
		return;
	}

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
	if (PhaseLockClear (nFlag))
	{
		return;
	}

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

// ---- multi-core rendering: helper threads ----
//
// Started by the audio thread (they inherit its scheduling, e.g. SCHED_FIFO
// under JACK), as "cores" 4.. (CMultiCoreSupport::ThisCore()). A wake bumps
// s_nWake; a helper spins on it for a while after its work (the next block
// of a period follows at once), then sleeps on it (futex).

static const unsigned MaxWorkers = 15;
static const unsigned FirstWorkerCore = 4;
static const uint64_t SpinNs = 200000;		// after a wake: spin 200 us before sleeping
static const unsigned SpinCheck = 256;		// the clock read every 256 spins: clock_gettime() is a
						// system call where the vDSO can't read the counter
						// (~900 ns on the Galaxy S5 mini's Exynos MCT)

static unsigned s_nWorkers = 0;
static volatile unsigned s_nWake = 0;		// futex word
static volatile unsigned s_nSleeping = 0;
static void (*volatile s_pFunc) (void) = nullptr;
static volatile unsigned s_nWakeCount = 0;	// helpers 0..n-1 take part

static void *WorkerMain (void *pParam)
{
	const unsigned nIndex = (unsigned) (uintptr_t) pParam;
	CMultiCoreSupport::SetThisCore (FirstWorkerCore + nIndex);
	t_bRenderThread = true;

	unsigned nSeen = __atomic_load_n (&s_nWake, __ATOMIC_ACQUIRE);
	while (true)
	{
		uint64_t nSpinStart = audio_cycle_counter ();
		unsigned nNow;
		unsigned nSpins = 0;
		while ((nNow = __atomic_load_n (&s_nWake, __ATOMIC_ACQUIRE)) == nSeen)
		{
			if (   ++nSpins % SpinCheck != 0
			    || audio_cycle_counter () - nSpinStart < SpinNs)
			{
				audio_cpu_relax ();
				continue;
			}
			__atomic_fetch_add (&s_nSleeping, 1, __ATOMIC_SEQ_CST);
			if (__atomic_load_n (&s_nWake, __ATOMIC_SEQ_CST) == nSeen)
			{
				syscall (SYS_futex, &s_nWake, FUTEX_WAIT_PRIVATE, nSeen, nullptr, nullptr, 0);
			}
			__atomic_fetch_sub (&s_nSleeping, 1, __ATOMIC_SEQ_CST);
			nSpinStart = audio_cycle_counter ();
		}
		nSeen = nNow;

		void (*pFunc) (void) = __atomic_load_n (&s_pFunc, __ATOMIC_RELAXED);
		if (pFunc && nIndex < __atomic_load_n (&s_nWakeCount, __ATOMIC_ACQUIRE))
		{
			(*pFunc) ();
		}
	}

	return nullptr;
}

unsigned audio_workers_start (unsigned nCount)
{
	if (nCount > MaxWorkers)
	{
		nCount = MaxWorkers;
	}

	while (s_nWorkers < nCount)
	{
		pthread_t Thread;
		if (pthread_create (&Thread, nullptr, WorkerMain, (void *) (uintptr_t) s_nWorkers) != 0)
		{
			LOGWARN ("Cannot start audio helper %u", s_nWorkers);

			break;
		}
		pthread_detach (Thread);
		char Name[16];
		snprintf (Name, sizeof Name, "mdt-audio%u", s_nWorkers + 1);
		pthread_setname_np (Thread, Name);
		s_nWorkers++;
	}

	return s_nWorkers;
}

void audio_workers_wake (void (*pFunc) (void), unsigned nCount)
{
	__atomic_store_n (&s_pFunc, pFunc, __ATOMIC_RELAXED);	// ordered by s_nWake
	__atomic_store_n (&s_nWakeCount, nCount, __ATOMIC_RELEASE);
	__atomic_fetch_add (&s_nWake, 1, __ATOMIC_SEQ_CST);
	if (__atomic_load_n (&s_nSleeping, __ATOMIC_SEQ_CST))
	{
		syscall (SYS_futex, &s_nWake, FUTEX_WAKE_PRIVATE, INT_MAX, nullptr, nullptr, 0);
	}
}

void audio_parallel_begin (void)
{
	t_bRenderThread = true;		// the audio thread
	__atomic_store_n (&s_bParallel, true, __ATOMIC_RELEASE);
}

void audio_parallel_end (void)
{
	__atomic_store_n (&s_bParallel, false, __ATOMIC_RELEASE);
}
