//
// Arduino.h
//
// Arduino/Teensyduino environment for MicroDexed-touch and the Teensy Audio
// Library on Circle. Semantics follow Teensyduino 4.x (cores/teensy4/
// wiring.h, core_pins.h, ...), so the sketch behaves as on the Teensy.
// Print, Stream and String are Teensy's own (teensycore/).
//
#ifndef _arduino_Arduino_h
#define _arduino_Arduino_h

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>
#include <math.h>
#include "avr/pgmspace.h"
#include "binary.h"
#include "teensyaudio_platform.h"

#define ARDUINO		10819
#define TEENSYDUINO_CIRCLE	1	// not TEENSYDUINO: no Teensy hardware

// memory placement attributes (FLASHMEM, EXTMEM, ...) are empty, see
// avr/pgmspace.h
#define F_CPU_ACTUAL	1500000000UL
#define F_CPU		F_CPU_ACTUAL

// see teensyaudio_platform.h
#define __disable_irq()		audio_lock_set (AUDIO_LOCK_IRQOFF)
#define __enable_irq()		audio_lock_clear (AUDIO_LOCK_IRQOFF)
#define AudioNoInterrupts()	audio_lock_set (AUDIO_LOCK_NOINT)
#define AudioInterrupts()	audio_lock_clear (AUDIO_LOCK_NOINT)
// Teensy implements AudioNoInterrupts() as NVIC_DISABLE_IRQ(IRQ_SOFTWARE),
// some objects use this form directly; other interrupts do not exist here
#define IRQ_SOFTWARE		70
#define NVIC_ENABLE_IRQ(n)	do { if ((n) == IRQ_SOFTWARE) AudioInterrupts (); } while (0)
#define NVIC_DISABLE_IRQ(n)	do { if ((n) == IRQ_SOFTWARE) AudioNoInterrupts (); } while (0)
#define NVIC_IS_ENABLED(n)	((n) == IRQ_SOFTWARE ? !(audio_lock_flags () & AUDIO_LOCK_NOINT) : 0)
#define NVIC_SET_PENDING(n)	do { } while (0)
#define sei()			__enable_irq ()
#define cli()			__disable_irq ()
#define interrupts()		__enable_irq ()
#define noInterrupts()		__disable_irq ()

#ifdef PI
#undef PI
#endif
#define PI		3.1415926535897932384626433832795
#define HALF_PI		1.5707963267948966192313216916398
#define TWO_PI		6.283185307179586476925286766559
#define DEG_TO_RAD	0.017453292519943295769236907684886
#define RAD_TO_DEG	57.295779513082320876798154814105
#ifndef M_PI
#define M_PI		3.1415926535897932384626433832795
#endif
#ifndef M_SQRT2
#define M_SQRT2		1.4142135623730950488016887
#endif

#define HIGH		1
#define LOW		0
#define INPUT		0
#define OUTPUT		1
#define INPUT_PULLUP	2
#define INPUT_PULLDOWN	3
#define OUTPUT_OPENDRAIN 4
#define INPUT_DISABLE	5
#define LSBFIRST	0
#define MSBFIRST	1
#define CHANGE		4
#define FALLING		2
#define RISING		3
#define LED_BUILTIN	13

#define lowByte(w)	((uint8_t) ((w) & 0xFF))
#define highByte(w)	((uint8_t) ((w) >> 8))
#define bitRead(value, bit)	(((value) >> (bit)) & 0x01)
#define bitSet(value, bit)	((value) |= (1UL << (bit)))
#define bitClear(value, bit)	((value) &= ~(1UL << (bit)))
#define bitWrite(value, bit, bitvalue) ((bitvalue) ? bitSet ((value), (bit)) : bitClear ((value), (bit)))
#define bit(b)		(1UL << (b))

#if __cplusplus >= 201103L && defined(__STRICT_ANSI__)
#define typeof(a)	decltype(a)
#endif

#define constrain(amt, low, high) ({ \
	typeof (amt) _amt = (amt); \
	typeof (low) _low = (low); \
	typeof (high) _high = (high); \
	(_amt < _low) ? _low : ((_amt > _high) ? _high : _amt); \
})
#define radians(deg)	((deg) * DEG_TO_RAD)
#define degrees(rad)	((rad) * RAD_TO_DEG)
#define sq(x) ({ typeof (x) _x = (x); _x * _x; })
#define stricmp(a, b)	strcasecmp (a, b)

typedef unsigned int word;
typedef unsigned int uint;		// from newlib's sys/types.h on the Teensy
typedef uint8_t byte;

#ifdef __cplusplus
typedef bool boolean;
#else
typedef uint8_t boolean;
#endif

#ifdef __cplusplus
extern "C" {
#endif

// time (arduino_time.cpp)
uint32_t millis (void);
uint32_t micros (void);
void delay (uint32_t ms);		// sleeps in a scheduler task on core 0
void delayMicroseconds (uint32_t us);
void yield (void);			// also runs EventResponders (yield type)
bool arduino_task_context (void);	// core 0, task level: not an "ISR"
void arduino_set_idle_handler (void (*pHandler) (void));	// from yield() and delay()

extern uint8_t yield_active_check_flags;
#define YIELD_CHECK_USB_SERIAL      0x01
#define YIELD_CHECK_HARDWARE_SERIAL 0x02
#define YIELD_CHECK_EVENT_RESPONDER 0x04
#define YIELD_CHECK_USB_SERIALUSB1  0x08
#define YIELD_CHECK_USB_SERIALUSB2  0x10

// digital/analog I/O (arduino_core.cpp); MicroDexed-touch uses Teensy pin
// numbers, a board HAL maps them to its hardware (see arduino_set_pin_handler)
void pinMode (uint8_t pin, uint8_t mode);
void digitalWrite (uint8_t pin, uint8_t val);
uint8_t digitalRead (uint8_t pin);
void analogWrite (uint8_t pin, int val);
int analogRead (uint8_t pin);
void attachInterrupt (uint8_t pin, void (*function) (void), int mode);
void detachInterrupt (uint8_t pin);
#define digitalWriteFast(pin, val)	digitalWrite (pin, val)
#define digitalReadFast(pin)		digitalRead (pin)
#define digitalPinToInterrupt(p)	(p)

typedef struct
{
	void (*pinMode) (uint8_t pin, uint8_t mode);
	void (*digitalWrite) (uint8_t pin, uint8_t val);
	uint8_t (*digitalRead) (uint8_t pin);		// default: HIGH (pull-up)
	int (*analogRead) (uint8_t pin);
	void (*analogWrite) (uint8_t pin, int val);
	void (*attachInterrupt) (uint8_t pin, void (*function) (void), int mode);
}
TArduinoPinHandler;

void arduino_set_pin_handler (const TArduinoPinHandler *pHandler);

// Teensy 4.x specifics
extern uint8_t external_psram_size;	// MB
void *extmem_malloc (size_t size);
void extmem_free (void *ptr);
void *extmem_calloc (size_t nmemb, size_t size);
void *extmem_realloc (void *ptr, size_t size);
// "PSRAM" is the heap; a host may watch it (e.g. to mlock it, host/linux/memlock.h):
// called after each extmem_*() with (nullptr, new, size) on allocation,
// (old, nullptr, 0) on free, (old, new, size) on reallocation; any thread
void arduino_set_extmem_handler (void (*pHandler) (void *pOld, void *pNew, size_t nSize));
float tempmonGetTemp (void);
void arm_dcache_flush (void *addr, uint32_t size);
void arm_dcache_delete (void *addr, uint32_t size);
void arm_dcache_flush_delete (void *addr, uint32_t size);

// misc (nonstd.c)
char *ultoa (unsigned long val, char *buf, int radix);
char *ltoa (long val, char *buf, int radix);
char *dtostrf (float val, int width, unsigned int precision, char *buf);

void setup (void);
void loop (void);

#ifdef __cplusplus
} // extern "C"

#include <type_traits>
#include <utility>

// from Teensyduino wiring.h
template <class T, class A, class B, class C, class D>
long map (T _x, A _in_min, B _in_max, C _out_min, D _out_max,
	  typename std::enable_if<std::is_integral<T>::value>::type * = 0)
{
	long x = _x, in_min = _in_min, in_max = _in_max, out_min = _out_min, out_max = _out_max;
	long in_range = in_max - in_min;
	long out_range = out_max - out_min;
	if (in_range == 0) return out_min + out_range / 2;
	long num = (x - in_min) * out_range;
	if (out_range >= 0) num += in_range / 2; else num -= in_range / 2;
	long result = num / in_range + out_min;
	if (out_range >= 0) { if (in_range * num < 0) return result - 1; }
	else { if (in_range * num >= 0) return result + 1; }
	return result;
}

template <class T, class A, class B, class C, class D>
T map (T x, A in_min, B in_max, C out_min, D out_max,
       typename std::enable_if<std::is_floating_point<T>::value>::type * = 0)
{
	return (x - (T) in_min) * ((T) out_max - (T) out_min) / ((T) in_max - (T) in_min) + (T) out_min;
}

template <class A, class B>
constexpr auto min (A &&a, B &&b) -> decltype (a < b ? std::forward<A> (a) : std::forward<B> (b))
{
	return a < b ? std::forward<A> (a) : std::forward<B> (b);
}

template <class A, class B>
constexpr auto max (A &&a, B &&b) -> decltype (a < b ? std::forward<A> (a) : std::forward<B> (b))
{
	return a >= b ? std::forward<A> (a) : std::forward<B> (b);
}

// Arduino random() overloads (newlib has long random(void))
long random (long howbig);
long random (long howsmall, long howbig);
void randomSeed (unsigned long seed);

#include "WString.h"
#include "Print.h"
#include "Stream.h"
#include "elapsedMillis.h"
#include "HardwareSerial.h"
#include "usb_midi.h"
#include "AudioStream.h"	// via usb_audio.h on the Teensy (USB_MIDI_AUDIO_SERIAL)

// Teensy CrashReport: never anything to report here
class CrashReportClass : public Printable
{
public:
	operator bool (void)			{ return false; }
	size_t printTo (Print &p) const override { return 0; }
	void clear (void)			{}
	void breadcrumb (unsigned num, unsigned value) {}
};
extern CrashReportClass CrashReport;

#endif // __cplusplus

#endif
