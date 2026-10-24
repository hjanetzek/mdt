//
// arduino_time.cpp
//
// Arduino time functions on Circle. CTimer's clock runs at 1 MHz on all
// cores, the scheduler only exists on core 0.
//
#include "Arduino.h"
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

static bool InTask (void)
{
	return    CMultiCoreSupport::ThisCore () == 0
	       && CurrentExecutionLevel () == TASK_LEVEL
	       && CScheduler::IsActive ();
}

void delay (uint32_t ms)
{
	if (InTask ())
	{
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
	if (InTask ())
	{
		CScheduler::Get ()->Yield ();
	}
}
