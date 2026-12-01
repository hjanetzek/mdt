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
void audio_workers_wake (void (*pFunc) (unsigned nHelper), unsigned nCount);	// helpers 0..nCount-1 call pFunc(index) once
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

// the floating-point control bits of the calling thread / core: flush to
// zero, default NaN, rounding (x86: MXCSR without its exception flags, FTZ
// and DAZ included; aarch64: FPCR; armv7: FPSCR's AHP, DN, FZ, RMode). The
// helpers render with the audio core's (AudioStream.cpp, per work item), so
// 1 and N threads compute the same also in the denormal range.
static inline uint32_t audio_fp_mode (void)
{
#if defined (__SSE__)
	return __builtin_ia32_stmxcsr () & ~0x3Fu;
#elif defined (__aarch64__)
	uint64_t nFPCR;
	__asm__ volatile ("mrs %0, fpcr" : "=r" (nFPCR));
	return (uint32_t) nFPCR;
#elif defined (__arm__) && defined (__ARM_FP)
	uint32_t nFPSCR;
	__asm__ volatile ("vmrs %0, fpscr" : "=r" (nFPSCR));
	return nFPSCR & 0x07C00000u;
#else
	return 0;
#endif
}

static inline void audio_fp_mode_set (uint32_t nMode)
{
#if defined (__SSE__)
	__builtin_ia32_ldmxcsr ((__builtin_ia32_stmxcsr () & 0x3Fu) | nMode);
#elif defined (__aarch64__)
	__asm__ volatile ("msr fpcr, %0" : : "r" ((uint64_t) nMode));
#elif defined (__arm__) && defined (__ARM_FP)
	uint32_t nFPSCR;
	__asm__ volatile ("vmrs %0, fpscr" : "=r" (nFPSCR));
	__asm__ volatile ("vmsr fpscr, %0" : : "r" ((nFPSCR & ~0x07C00000u) | nMode));
#else
	(void) nMode;
#endif
}

// the flush-to-zero bits of audio_fp_mode() (test aid: the host's --audio-ftz)
static inline uint32_t audio_fp_flush_bits (void)
{
#if defined (__SSE__)
	return 0x8040u;			// FTZ, DAZ
#elif defined (__aarch64__) || (defined (__arm__) && defined (__ARM_FP))
	return 1u << 24;		// FZ
#else
	return 0;
#endif
}

// free running high resolution counter, used for processor usage statistics
uint64_t audio_cycle_counter (void);
uint32_t audio_cycle_counter_hz (void);

#ifdef __cplusplus
}
#endif

#endif
