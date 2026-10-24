//
// DMAChannel.h
//
// Teensy DMA channels are not available; the types exist so that headers
// declaring DMA members compile. Code using them must not run on Circle.
//
#ifndef _arduino_DMAChannel_h
#define _arduino_DMAChannel_h

#include "Arduino.h"

class DMABaseClass
{
public:
	void disable (void)				{}
	void enable (void)				{}
	void clearInterrupt (void)			{}
	void clearComplete (void)			{}
	bool complete (void)				{ return true; }
	void attachInterrupt (void (*isr) (void), uint8_t prio = 128) {}
	void detachInterrupt (void)			{}
	void triggerAtHardwareEvent (uint8_t source)	{}
	void triggerContinuously (void)			{}
	void interruptAtCompletion (void)		{}
	void interruptAtHalf (void)			{}
	void disableOnCompletion (void)			{}
	void replaceSettingsOnCompletion (const DMABaseClass &settings) {}
	template <typename T> void sourceBuffer (volatile const T *p, unsigned int len) {}
	template <typename T> void destinationBuffer (volatile T *p, unsigned int len) {}
	template <typename T> void source (volatile const T &p) {}
	template <typename T> void destination (volatile T &p) {}
	void transferSize (unsigned int len)		{}
	void transferCount (unsigned int len)		{}
};

class DMASetting : public DMABaseClass
{
};

class DMAChannel : public DMABaseClass
{
public:
	void begin (bool force = false)			{}
	void release (void)				{}
	void triggerManual (void)			{}
	uint8_t channel = 0;
};

#endif
