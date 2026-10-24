//
// Arduino.h
//
// Minimal Arduino/Teensyduino environment for the Teensy Audio Library on
// Circle. The full compatibility layer for MicroDexed-touch builds on this.
//
#ifndef _teensyaudio_Arduino_h
#define _teensyaudio_Arduino_h

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "teensyaudio_platform.h"

// memory placement attributes of Teensy 4.x are meaningless here
#define PROGMEM
#define FLASHMEM
#define DMAMEM
#define EXTMEM
#define FASTRUN
#define PSTR(s)			(s)
#define F(s)			(s)
#define pgm_read_byte(addr)	(*(const uint8_t *) (addr))
#define pgm_read_word(addr)	(*(const uint16_t *) (addr))
#define pgm_read_dword(addr)	(*(const uint32_t *) (addr))
#define pgm_read_float(addr)	(*(const float *) (addr))

// see teensyaudio_platform.h
#define __disable_irq()		audio_lock_set (AUDIO_LOCK_IRQOFF)
#define __enable_irq()		audio_lock_clear (AUDIO_LOCK_IRQOFF)
#define AudioNoInterrupts()	audio_lock_set (AUDIO_LOCK_NOINT)
#define AudioInterrupts()	audio_lock_clear (AUDIO_LOCK_NOINT)

#ifndef PI
#define PI			3.1415926535897932384626433832795
#endif
#define HALF_PI			1.5707963267948966192313216916398
#define TWO_PI			6.283185307179586476925286766559

#ifdef __cplusplus
extern "C" {
#endif

// time (arduino_time.cpp)
uint32_t millis (void);
uint32_t micros (void);
void delay (uint32_t ms);		// sleeps in a scheduler task on core 0
void delayMicroseconds (uint32_t us);
void yield (void);

#ifdef __cplusplus
}

#include <algorithm>

using std::min;
using std::max;

template <class T, class L, class H>
static inline T constrain (T x, L lo, H hi)
{
	return x < lo ? (T) lo : (x > hi ? (T) hi : x);
}

// from Teensyduino elapsedMillis.h
class elapsedMillis
{
public:
	elapsedMillis (void)			{ ms = millis (); }
	elapsedMillis (unsigned long val)	{ ms = millis () - val; }
	elapsedMillis (const elapsedMillis &orig) { ms = orig.ms; }
	operator unsigned long () const		{ return millis () - ms; }
	elapsedMillis &operator = (const elapsedMillis &rhs) { ms = rhs.ms; return *this; }
	elapsedMillis &operator = (unsigned long val) { ms = millis () - val; return *this; }
	elapsedMillis &operator -= (unsigned long val) { ms += val; return *this; }
	elapsedMillis &operator += (unsigned long val) { ms -= val; return *this; }
	elapsedMillis operator - (int val) const { elapsedMillis r (*this); r.ms += val; return r; }
	elapsedMillis operator - (unsigned int val) const { elapsedMillis r (*this); r.ms += val; return r; }
	elapsedMillis operator - (long val) const { elapsedMillis r (*this); r.ms += val; return r; }
	elapsedMillis operator - (unsigned long val) const { elapsedMillis r (*this); r.ms += val; return r; }
	elapsedMillis operator + (int val) const { elapsedMillis r (*this); r.ms -= val; return r; }
	elapsedMillis operator + (unsigned int val) const { elapsedMillis r (*this); r.ms -= val; return r; }
	elapsedMillis operator + (long val) const { elapsedMillis r (*this); r.ms -= val; return r; }
	elapsedMillis operator + (unsigned long val) const { elapsedMillis r (*this); r.ms -= val; return r; }

private:
	unsigned long ms;
};

class elapsedMicros
{
public:
	elapsedMicros (void)			{ us = micros (); }
	elapsedMicros (unsigned long val)	{ us = micros () - val; }
	elapsedMicros (const elapsedMicros &orig) { us = orig.us; }
	operator unsigned long () const		{ return micros () - us; }
	elapsedMicros &operator = (const elapsedMicros &rhs) { us = rhs.us; return *this; }
	elapsedMicros &operator = (unsigned long val) { us = micros () - val; return *this; }
	elapsedMicros &operator -= (unsigned long val) { us += val; return *this; }
	elapsedMicros &operator += (unsigned long val) { us -= val; return *this; }
	elapsedMicros operator - (int val) const { elapsedMicros r (*this); r.us += val; return r; }
	elapsedMicros operator - (unsigned int val) const { elapsedMicros r (*this); r.us += val; return r; }
	elapsedMicros operator - (long val) const { elapsedMicros r (*this); r.us += val; return r; }
	elapsedMicros operator - (unsigned long val) const { elapsedMicros r (*this); r.us += val; return r; }
	elapsedMicros operator + (int val) const { elapsedMicros r (*this); r.us -= val; return r; }
	elapsedMicros operator + (unsigned int val) const { elapsedMicros r (*this); r.us -= val; return r; }
	elapsedMicros operator + (long val) const { elapsedMicros r (*this); r.us -= val; return r; }
	elapsedMicros operator + (unsigned long val) const { elapsedMicros r (*this); r.us -= val; return r; }

private:
	unsigned long us;
};

#endif

#endif
