//
// circle/timer.h - the subset of Circle's CTimer used by the shared port
// code (Linux host build): a 1 MHz clock from CLOCK_MONOTONIC, counting
// from the program start like Circle's from boot
//
#ifndef _circle_timer_h
#define _circle_timer_h

#include <circle/types.h>
#include <time.h>
#include <unistd.h>

#define CLOCKHZ		1000000

class CTimer
{
public:
	static CTimer *Get (void)		{ static CTimer Timer; return &Timer; }

	static u64 GetClockTicks64 (void)
	{
		static const u64 nStart = Now ();
		return Now () - nStart;
	}

	unsigned GetClockTicks (void)		{ return (unsigned) GetClockTicks64 (); }
	unsigned GetUptime (void)		{ return (unsigned) (GetClockTicks64 () / 1000000); }

	static u64 Now (void)
	{
		timespec Time;
		clock_gettime (CLOCK_MONOTONIC, &Time);
		return (u64) Time.tv_sec * 1000000 + Time.tv_nsec / 1000;
	}

	static void SimpleMsDelay (unsigned nMilliSeconds)	{ usleep (nMilliSeconds * 1000); }
	static void SimpleusDelay (unsigned nMicroSeconds)	{ usleep (nMicroSeconds); }
};

#endif
