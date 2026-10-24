//
// teensyaudio_platform.h
//
// Platform layer of the Teensy Audio Library port (Circle and host builds).
//
// On Teensy the graph update runs in a low priority software interrupt.
// Two non-counting mechanisms keep it out:
//   __disable_irq()/__enable_irq()          short critical sections
//   AudioNoInterrupts()/AudioInterrupts()   hold off the whole update
// Here the graph runs on its own core, so both map to one cross-core lock.
// The owning core holds it with independent flags (update, irqoff, noint);
// each flag keeps the Teensy semantics (idempotent, not counting) and the
// lock is released only when all flags of the owner are clear.
//
#ifndef _teensyaudio_platform_h
#define _teensyaudio_platform_h

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	AUDIO_LOCK_UPDATE = 1 << 0,	// held by the audio core during update_all()
	AUDIO_LOCK_IRQOFF = 1 << 1,	// __disable_irq()
	AUDIO_LOCK_NOINT  = 1 << 2,	// AudioNoInterrupts()
	AUDIO_LOCK_ISR    = 1 << 3	// held around timer callbacks ("ISRs")
};

void audio_lock_set (unsigned flag);
void audio_lock_clear (unsigned flag);
unsigned audio_lock_flags (void);	// flags held by the calling core

// free running high resolution counter, used for processor usage statistics
uint64_t audio_cycle_counter (void);
uint32_t audio_cycle_counter_hz (void);

#ifdef __cplusplus
}
#endif

#endif
