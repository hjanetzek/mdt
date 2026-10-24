//
// arduino_time.cpp
//
// Arduino time functions on Circle. CTimer's clock runs at 1 MHz on all
// cores, the scheduler only exists on core 0.
//
#include "Arduino.h"
#include "EventResponder.h"
#include <circle/timer.h>
#include <circle/multicore.h>
#include <circle/sched/scheduler.h>

uint32_t millis (void)
{
	return (uint32_t) (CTimer::GetClockTicks64 () / (CLOCKHZ / 1000));
}

uint32_t micros (void)
{
	return (uint32_t) (CTimer::GetClockTicks64 () / (CLOCKHZ / 1000000));
}

uint8_t yield_active_check_flags = 0;

static void (*s_pIdleHandler) (void) = nullptr;

void arduino_set_idle_handler (void (*pHandler) (void))
{
	s_pIdleHandler = pHandler;
}

bool arduino_task_context (void)
{
	return    CMultiCoreSupport::ThisCore () == 0
	       && CurrentExecutionLevel () == TASK_LEVEL
	       && CScheduler::IsActive ();
}

void delay (uint32_t ms)
{
	if (arduino_task_context ())
	{
		if (s_pIdleHandler)
		{
			(*s_pIdleHandler) ();
		}

		CScheduler::Get ()->MsSleep (ms);
	}
	else
	{
		CTimer::SimpleMsDelay (ms);
	}
}

void delayMicroseconds (uint32_t us)
{
	CTimer::SimpleusDelay (us);
}

void yield (void)
{
	if (!arduino_task_context ())
	{
		return;
	}

	if (yield_active_check_flags & YIELD_CHECK_EVENT_RESPONDER)
	{
		EventResponder::runFromYield ();
	}

	if (s_pIdleHandler)
	{
		(*s_pIdleHandler) ();
	}

	CScheduler::Get ()->Yield ();
}
