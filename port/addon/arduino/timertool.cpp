//
// timertool.cpp
//
// TeensyTimerTool timers on a dedicated core, see TeensyTimerTool.h.
//
#include "TeensyTimerTool.h"
#include "teensyaudio_platform.h"
#include <circle/multicore.h>
#include <circle/synchronize.h>
#include <circle/logger.h>
#include <assert.h>
#ifdef MDT_HOST
#include <unistd.h>
#endif

using namespace TeensyTimerTool;

static const char From[] = "timer";

static const unsigned MaxTimers = 32;
static const unsigned NoSlot = ~0U;
static const unsigned NoCore = ~0U;

struct TTimerSlot
{
	bool bUsed;
	bool bActive;
	bool bPeriodic;
	volatile bool bRunning;		// callback executing on the timer core
	uint64_t nPeriod;		// counter ticks
	uint64_t nDue;			// counter value
	callback_t Callback;
};

static TTimerSlot s_Slots[MaxTimers];
static volatile int s_nTableLock = 0;
static volatile unsigned s_nTimerCore = NoCore;
static double s_fTicksPerUs = 0.0;

static void (*s_pPoll) (void *pParam) = nullptr;
static void *s_pPollParam = nullptr;
static unsigned s_nPollIntervalUs = 1000;

static void Lock (void)
{
	while (__atomic_exchange_n (&s_nTableLock, 1, __ATOMIC_ACQUIRE))
	{
		// spin
	}
}

static void Unlock (void)
{
	__atomic_store_n (&s_nTableLock, 0, __ATOMIC_RELEASE);
}

static uint64_t ToTicks (double us)
{
	if (s_fTicksPerUs == 0.0)
	{
		s_fTicksPerUs = audio_cycle_counter_hz () / 1e6;
	}

	return us > 0.0 ? (uint64_t) (us * s_fTicksPerUs + 0.5) : 0;
}

// wait until the callback of a slot has finished, unless called from it
static void WaitIdle (unsigned nSlot)
{
	if (CMultiCoreSupport::ThisCore () == s_nTimerCore)
	{
		return;
	}

	while (s_Slots[nSlot].bRunning)
	{
		// spin
	}
}

BaseTimer::BaseTimer (TimerGenerator generator)
:	m_nSlot (NoSlot)
{
	// constructed statically, before any other core runs
	for (unsigned i = 0; i < MaxTimers; i++)
	{
		if (!s_Slots[i].bUsed)
		{
			s_Slots[i].bUsed = true;
			m_nSlot = i;

			break;
		}
	}
}

BaseTimer::~BaseTimer (void)
{
	if (m_nSlot != NoSlot)
	{
		stop ();
		WaitIdle (m_nSlot);
		s_Slots[m_nSlot].bUsed = false;
	}
}

errorCode BaseTimer::doBegin (callback_t callback, double period_us, bool periodic, bool start)
{
	if (m_nSlot == NoSlot)
	{
		return errorCode::noFreeChannel;
	}

	TTimerSlot *pSlot = &s_Slots[m_nSlot];

	Lock ();
	pSlot->bActive = false;
	Unlock ();
	WaitIdle (m_nSlot);

	pSlot->Callback = callback;	// the timer core does not touch it now
	pSlot->bPeriodic = periodic;
	pSlot->nPeriod = ToTicks (period_us);

	if (start)
	{
		return this->start ();
	}

	return errorCode::OK;
}

errorCode BaseTimer::start (void)
{
	if (m_nSlot == NoSlot)
	{
		return errorCode::notInitialized;
	}

	TTimerSlot *pSlot = &s_Slots[m_nSlot];
	if (!pSlot->Callback)
	{
		return errorCode::notInitialized;
	}

	Lock ();
	pSlot->nDue = audio_cycle_counter () + pSlot->nPeriod;
	pSlot->bActive = true;
	Unlock ();

	return errorCode::OK;
}

errorCode BaseTimer::stop (void)
{
	if (m_nSlot == NoSlot)
	{
		return errorCode::notInitialized;
	}

	Lock ();
	s_Slots[m_nSlot].bActive = false;
	Unlock ();

	return errorCode::OK;
}

errorCode BaseTimer::doSetPeriod (double period_us)
{
	if (m_nSlot == NoSlot)
	{
		return errorCode::notInitialized;
	}

	// takes effect after the next expiry, as on the Teensy
	Lock ();
	s_Slots[m_nSlot].nPeriod = ToTicks (period_us);
	Unlock ();

	return errorCode::OK;
}

errorCode BaseTimer::doTrigger (double delay_us)
{
	if (m_nSlot == NoSlot)
	{
		return errorCode::notInitialized;
	}

	TTimerSlot *pSlot = &s_Slots[m_nSlot];
	if (!pSlot->Callback)
	{
		return errorCode::notInitialized;
	}

	Lock ();
	pSlot->nDue = audio_cycle_counter () + ToTicks (delay_us);
	pSlot->bActive = true;
	Unlock ();

	return errorCode::OK;
}

void arduino_timer_set_poll (void (*pPoll) (void *pParam), void *pParam, unsigned nIntervalUs)
{
	s_pPollParam = pParam;
	s_nPollIntervalUs = nIntervalUs;
	s_pPoll = pPoll;
}

void arduino_timer_run (void)
{
	s_nTimerCore = CMultiCoreSupport::ThisCore ();
	ToTicks (0.0);

	LOGNOTE ("Timer service running on core %u", s_nTimerCore);

	uint64_t nNextPoll = audio_cycle_counter ();

	while (true)
	{
		uint64_t nNow = audio_cycle_counter ();

		if (   s_pPoll
		    && (int64_t) (nNow - nNextPoll) >= 0)
		{
			nNextPoll = nNow + ToTicks (s_nPollIntervalUs);
			(*s_pPoll) (s_pPollParam);
			nNow = audio_cycle_counter ();
		}

		for (unsigned i = 0; i < MaxTimers; i++)
		{
			TTimerSlot *pSlot = &s_Slots[i];
			if (   !pSlot->bActive
			    || (int64_t) (nNow - pSlot->nDue) < 0)
			{
				continue;
			}

			Lock ();
			if (   !pSlot->bActive
			    || (int64_t) (nNow - pSlot->nDue) < 0)
			{
				Unlock ();

				continue;
			}

			if (pSlot->bPeriodic && pSlot->nPeriod > 0)
			{
				pSlot->nDue += pSlot->nPeriod;
				if ((int64_t) (nNow - pSlot->nDue) > 0)
				{
					pSlot->nDue = nNow + pSlot->nPeriod;	// missed, no burst
				}
			}
			else
			{
				pSlot->bActive = false;
			}

			pSlot->bRunning = true;
			Unlock ();

			audio_lock_set (AUDIO_LOCK_ISR);
			pSlot->Callback ();
			audio_lock_clear (AUDIO_LOCK_ISR);

			pSlot->bRunning = false;
		}

#ifdef MDT_HOST
		usleep (50);		// Linux host build: no core of its own
#else
		WaitForEvent ();	// the next timer event stream tick (~19 us)
#endif
	}
}
