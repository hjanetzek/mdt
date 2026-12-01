//
// platform_circle.cpp
//
// Circle implementation of teensyaudio_platform.h
//
#include "teensyaudio_platform.h"
#include <circle/multicore.h>
#include <circle/types.h>
#include <circle/sysconfig.h>
#include <assert.h>

static const unsigned NoOwner = 0xFF;

static volatile unsigned s_nOwner = NoOwner;
static volatile unsigned s_nFlags = 0;		// only touched by the owner
static u64 s_nSavedDAIF;			// IRQ state before AUDIO_LOCK_IRQOFF

static inline u64 ReadDAIF (void)
{
	u64 nDAIF;
	asm volatile ("mrs %0, daif" : "=r" (nDAIF));

	return nDAIF;
}

static inline void Acquire (unsigned nCore)
{
	unsigned nExpected;
	do
	{
		nExpected = NoOwner;
	}
	while (!__atomic_compare_exchange_n (&s_nOwner, &nExpected, nCore, TRUE,
					     __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
}

static inline void Release (void)
{
	__atomic_store_n (&s_nOwner, NoOwner, __ATOMIC_RELEASE);
}

// multi-core rendering: during the parallel phase the render cores (the
// audio core, helpers) take this lock instead (teensyaudio_platform.h); the
// audio core holds the audio lock meanwhile
static volatile bool s_bParallel = false;
static volatile unsigned s_nPhaseLock = 0;
static volatile bool s_bRenderCore[CORES] = {false};	// running audio work now (not a timer callback)
static unsigned s_nPhaseFlags[CORES];		// per core, only touched by that core

static inline bool PhaseLockSet (unsigned nCore, unsigned nFlag)
{
	if (   !s_bRenderCore[nCore]
	    || !__atomic_load_n (&s_bParallel, __ATOMIC_ACQUIRE))
	{
		return false;
	}

	if (s_nPhaseFlags[nCore] == 0)
	{
		while (__atomic_exchange_n (&s_nPhaseLock, 1, __ATOMIC_ACQUIRE))
		{
			while (__atomic_load_n (&s_nPhaseLock, __ATOMIC_RELAXED))
			{
				audio_cpu_relax ();
			}
		}
	}
	s_nPhaseFlags[nCore] |= nFlag;

	return true;
}

static inline bool PhaseLockClear (unsigned nCore, unsigned nFlag)
{
	if (s_nPhaseFlags[nCore] == 0)
	{
		return false;
	}

	s_nPhaseFlags[nCore] &= ~nFlag;
	if (s_nPhaseFlags[nCore] == 0)
	{
		__atomic_store_n (&s_nPhaseLock, 0, __ATOMIC_RELEASE);
	}

	return true;
}

void audio_lock_set (unsigned nFlag)
{
	unsigned nCore = CMultiCoreSupport::ThisCore ();
	if (PhaseLockSet (nCore, nFlag))
	{
		return;
	}

	if (__atomic_load_n (&s_nOwner, __ATOMIC_ACQUIRE) != nCore)
	{
		// spin with IRQs enabled, the audio core may hold the lock for
		// a whole update (< 3 ms)
		Acquire (nCore);
		assert (s_nFlags == 0);
	}

	if (   nFlag == AUDIO_LOCK_IRQOFF
	    && !(s_nFlags & AUDIO_LOCK_IRQOFF))
	{
		u64 nDAIF = ReadDAIF ();
		asm volatile ("msr daifset, #2" ::: "memory");	// mask IRQ
		s_nSavedDAIF = nDAIF;
	}

	s_nFlags |= nFlag;
}

void audio_lock_clear (unsigned nFlag)
{
	if (PhaseLockClear (CMultiCoreSupport::ThisCore (), nFlag))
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

	u64 nRestoreDAIF = s_nSavedDAIF;

	if (s_nFlags == 0)
	{
		Release ();
	}

	if (nFlag == AUDIO_LOCK_IRQOFF)
	{
		asm volatile ("msr daif, %0" :: "r" (nRestoreDAIF) : "memory");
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
	u64 nCount;
	asm volatile ("isb; mrs %0, cntpct_el0" : "=r" (nCount));

	return nCount;
}

uint32_t audio_cycle_counter_hz (void)
{
	u64 nFreq;
	asm volatile ("mrs %0, cntfrq_el0" : "=r" (nFreq));

	return (uint32_t) nFreq;
}

// multi-core rendering: helper cores. A core that calls audio_worker_poll()
// from its loop (the timer service on core 3: arduino_timer_run()) is a
// helper; a wake bumps s_nWake and sends an event (its loop may wait in WFE),
// the helper runs the function on its next poll. A helper busy with its own
// work (a timer callback, the display) is late: the audio core renders the
// tasks itself meanwhile and waits only for those a helper claimed.

static volatile unsigned s_nHelperMask = 0;	// cores that poll
static volatile unsigned s_nWake = 0;
static void (*volatile s_pFunc) (unsigned) = nullptr;
static volatile unsigned s_nWakeCount = 0;	// helpers 0..n-1 take part
static unsigned s_nSeen[CORES];
static unsigned s_nHelperIndex[CORES];
static unsigned s_nHelpers = 0;			// started (indices given)

unsigned audio_workers_start (unsigned nCount)
{
	// the helpers polling so far, in core order
	unsigned nMask = __atomic_load_n (&s_nHelperMask, __ATOMIC_ACQUIRE);
	s_nHelpers = 0;
	for (unsigned nCore = 0; nCore < CORES && s_nHelpers < nCount; nCore++)
	{
		if (nMask & (1U << nCore))
		{
			s_nHelperIndex[nCore] = s_nHelpers++;
		}
	}

	return s_nHelpers;
}

void audio_workers_wake (void (*pFunc) (unsigned), unsigned nCount)
{
	__atomic_store_n (&s_pFunc, pFunc, __ATOMIC_RELAXED);	// ordered by s_nWake
	__atomic_store_n (&s_nWakeCount, nCount, __ATOMIC_RELEASE);
	__atomic_fetch_add (&s_nWake, 1, __ATOMIC_SEQ_CST);
	asm volatile ("dsb sy; sev" ::: "memory");
}

void audio_worker_poll (void)
{
	const unsigned nCore = CMultiCoreSupport::ThisCore ();
	if (!(s_nHelperMask & (1U << nCore)))
	{
		s_nSeen[nCore] = __atomic_load_n (&s_nWake, __ATOMIC_ACQUIRE);
		s_nHelperIndex[nCore] = ~0U;			// until audio_workers_start()
		__atomic_fetch_or (&s_nHelperMask, 1U << nCore, __ATOMIC_RELEASE);

		return;
	}

	const unsigned nWake = __atomic_load_n (&s_nWake, __ATOMIC_ACQUIRE);
	if (nWake == s_nSeen[nCore])
	{
		return;
	}
	s_nSeen[nCore] = nWake;

	void (*pFunc) (unsigned) = __atomic_load_n (&s_pFunc, __ATOMIC_RELAXED);
	if (pFunc && s_nHelperIndex[nCore] < __atomic_load_n (&s_nWakeCount, __ATOMIC_ACQUIRE))
	{
		// only here its lock calls are the render lock: the timer
		// callbacks of this core keep taking the audio lock (they wait
		// for the update, as before)
		// (with the audio core's floating-point bits, AudioStream.cpp;
		// its own again afterwards)
		const uint32_t nFPMode = audio_fp_mode ();
		s_bRenderCore[nCore] = true;
		(*pFunc) (s_nHelperIndex[nCore]);
		s_bRenderCore[nCore] = false;
		if (audio_fp_mode () != nFPMode)
		{
			audio_fp_mode_set (nFPMode);
		}
	}
}

void audio_parallel_begin (void)
{
	s_bRenderCore[CMultiCoreSupport::ThisCore ()] = true;	// the audio core
	__atomic_store_n (&s_bParallel, true, __ATOMIC_RELEASE);
}

void audio_parallel_end (void)
{
	__atomic_store_n (&s_bParallel, false, __ATOMIC_RELEASE);
	s_bRenderCore[CMultiCoreSupport::ThisCore ()] = false;
}
