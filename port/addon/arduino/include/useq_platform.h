//
// useq_platform.h
//
// The platform of MicroDexed-touch's unified sequencer on the port (Circle and
// the host builds), included by sequencer/unified_seq_config.h when found.
// As on the Teensy: the lock keeps the timer callbacks (the sequencer's tick)
// out, here with __disable_irq(), the cross-core audio lock (Arduino.h),
// which the timer callbacks hold while they run. It nests like the Teensy's
// PRIMASK save / restore. Allocation from "PSRAM" (extmem_malloc()).
//
#ifndef _arduino_useq_platform_h
#define _arduino_useq_platform_h

#include <Arduino.h>

struct UseqLock
{
	bool bWasOff;		// the lock was held already (nested, or in a callback)
	UseqLock (void) : bWasOff ((audio_lock_flags () & AUDIO_LOCK_IRQOFF) != 0) { __disable_irq (); }
	~UseqLock (void) { if (!bWasOff) __enable_irq (); }
};

inline void *useq_malloc (size_t n)	{ return extmem_malloc (n); }
inline void useq_free (void *p)		{ if (p) extmem_free (p); }
inline void useq_wait (void)		{ yield (); }

#endif
