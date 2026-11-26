//
// platform_circle.cpp
//
// Circle implementation of teensyaudio_platform.h
//
#include "teensyaudio_platform.h"
#include <circle/multicore.h>
#include <circle/types.h>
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

void audio_lock_set (unsigned nFlag)
{
	unsigned nCore = CMultiCoreSupport::ThisCore ();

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

// multi-core rendering: no helper cores yet (cores 2 and 3 run the display
// and the timers; see port/PLUGIN_PLAN.md)
unsigned audio_workers_start (unsigned nCount)
{
	return 0;
}

void audio_workers_wake (void (*pFunc) (void), unsigned nCount)
{
}

void audio_parallel_begin (void)
{
}

void audio_parallel_end (void)
{
}
