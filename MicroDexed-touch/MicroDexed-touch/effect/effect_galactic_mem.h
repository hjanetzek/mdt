/*
   Airwindows Galactic reverbs for MicroDexed-touch: where they are built and
   where their delay lines live.

   GALACTIC_REVERBS: Galactic, Galactic2 and Galactic3 are alternatives to the
   plate reverb in
     - the Linux/Circle ports (MDT_CIRCLE): in ordinary RAM, the delay lines in
       double precision as in the original (Galactic: float)
     - Teensy 4.1 builds with PSRAM (-D PSRAM): in the external PSRAM, the
       delay lines as 32-bit floats (half the PSRAM traffic); with no PSRAM
       chip fitted they can't be allocated and the plate is used
   Teensy builds without PSRAM have the plate only.
*/

#ifndef _EFFECT_GALACTIC_MEM_H
#define _EFFECT_GALACTIC_MEM_H

#if defined(MDT_CIRCLE) || defined(PSRAM)
#define GALACTIC_REVERBS
#endif

#ifdef GALACTIC_REVERBS

#include <stddef.h>
#include <stdint.h>

#if defined(MDT_CIRCLE)
typedef double galactic_sample_t;          // Galactic2/3 delay lines: the original's precision
#define galactic_sin(x) sin(x)
#else
typedef float galactic_sample_t;           // Teensy: PSRAM, half the traffic
#define galactic_sin(x) sinf((float)(x))   // Cortex-M7: single precision sinf is much faster
#endif

static inline double galactic_pow4(double x) { double x2 = x * x; return x2 * x2; }   // pow(x,4)

// zeroed memory for the delay lines; nullptr: none (Teensy: no PSRAM chip)
void *galactic_alloc(size_t bytes);
void galactic_free(void *p);

#endif // GALACTIC_REVERBS
#endif // _EFFECT_GALACTIC_MEM_H
