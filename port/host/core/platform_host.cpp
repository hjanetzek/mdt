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

static const unsigned NoOwner = 0xFF;

static volatile unsigned s_nOwner = NoOwner;
static volatile unsigned s_nFlags = 0;		// only touched by the owner

static inline void Acquire (unsigned nCore)
{
	unsigned nExpected;
	unsigned nSpins = 0;
	do
	{
		nExpected = NoOwner;

		if (++nSpins % 1000 == 0)
		{
			sched_yield ();		// the owner may be preempted
		}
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
		Acquire (nCore);
		assert (s_nFlags == 0);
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

	if (s_nFlags == 0)
	{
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
