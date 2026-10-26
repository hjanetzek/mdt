//
// arduino_time_host.cpp
//
// Arduino time functions for the Linux host build (see arduino_time.cpp).
// The sketch runs on "core" 0 (the sketch thread).
//
#include "Arduino.h"
#include "EventResponder.h"
#include <circle/multicore.h>
#include <time.h>

static uint64_t Microseconds (void)
{
	static uint64_t s_nStart = 0;

	timespec Now;
	clock_gettime (CLOCK_MONOTONIC, &Now);
	uint64_t nNow = (uint64_t) Now.tv_sec * 1000000 + Now.tv_nsec / 1000;
	if (s_nStart == 0)
	{
		s_nStart = nNow;
	}

	return nNow - s_nStart;
}

uint32_t millis (void)
{
	return (uint32_t) (Microseconds () / 1000);
}

uint32_t micros (void)
{
	return (uint32_t) Microseconds ();
}

uint8_t yield_active_check_flags = 0;

static void (*s_pIdleHandler) (void) = nullptr;

void arduino_set_idle_handler (void (*pHandler) (void))
{
	s_pIdleHandler = pHandler;
}

bool arduino_task_context (void)
{
	return CMultiCoreSupport::ThisCore () == 0;
}

static void Sleep (uint64_t nMicroseconds)
{
	timespec Time;
	Time.tv_sec = nMicroseconds / 1000000;
	Time.tv_nsec = (nMicroseconds % 1000000) * 1000;
	while (nanosleep (&Time, &Time) != 0)
	{
		// interrupted, sleep the rest
	}
}

void delay (uint32_t ms)
{
	if (arduino_task_context () && s_pIdleHandler)
	{
		(*s_pIdleHandler) ();
	}

	Sleep ((uint64_t) ms * 1000);
}

void delayMicroseconds (uint32_t us)
{
	uint64_t nEnd = Microseconds () + us;
	if (us > 100)
	{
		Sleep (us - 50);
	}
	while (Microseconds () < nEnd)
	{
		// spin the rest
	}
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
}
