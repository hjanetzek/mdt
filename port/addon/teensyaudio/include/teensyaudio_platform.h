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

// multi-core rendering (AudioStream.cpp: tasks of the update list on helper
// threads / cores while the audio core renders too). The platform's
// helpers ("workers") call the function given to audio_workers_wake();
// during the parallel phase (audio_parallel_begin() .. _end(), on the audio
// core, which holds the audio lock) the render threads' lock calls
// (__disable_irq() in the block pool, ...) take a lock among the render
// threads instead, so they exclude each other but don't wait for the audio
// lock their audio core holds. Platforms without helpers return 0.
unsigned audio_workers_start (unsigned nCount);		// up to nCount helpers; how many run
void audio_workers_wake (void (*pFunc) (void), unsigned nCount);	// helpers 0..nCount-1 call pFunc() once
void audio_worker_poll (void);		// Circle: a helper core's loop calls it (often)
void audio_parallel_begin (void);
void audio_parallel_end (void);
static inline void audio_cpu_relax (void)
{
#if defined (__x86_64__) || defined (__i386__)
	__builtin_ia32_pause ();
#elif defined (__aarch64__) || defined (__arm__)
	__asm__ volatile ("yield");
#endif
}

// free running high resolution counter, used for processor usage statistics
uint64_t audio_cycle_counter (void);
uint32_t audio_cycle_counter_hz (void);

#ifdef __cplusplus
}
#endif

#endif
