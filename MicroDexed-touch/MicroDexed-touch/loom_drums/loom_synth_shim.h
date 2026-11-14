/* SPDX-License-Identifier: MPL-2.0 */
/* Stand-in for the few definitions loom_drumline.c needs from LOOM-8's synth.h, sample.h and d909.h, so that the
 * vendored drum engine builds without the rest of LOOM-8.
 *
 * - The parameter byte layout (DP_*, TP_*, DF_*, FT_*) is copied from LOOM-8's app/dsp/synth.h (MPL-2.0,
 *   Copyright (C) 2026 Charles Vestal), reduced to the entries the drum engine uses. Only the names matter: the
 *   engine addresses par[] symbolically.
 * - The sample bank (sample.h) and the 909 models (d909.h) are NOT part of this port: the stubs below make the
 *   "sample" and "909" models play silence (a sample key finds no sample, a 909 hit finds no voice).
 *
 * See loom_drums/NOTICE.md for the origin and licences of the files in this folder. */
#pragma once
#include <stdint.h>

#define SY_SR 44100.0f
#define SY_CHUNK 64                   /* pan / volume / sends are re-read this often */

/* a drum key's parameters (synth.h) */
enum { DP_MODEL, DP_K1, DP_K2, DP_K3, DP_K4, DP_RANDOM, DP_PAN, DP_VOLUME, DP_MODE,
       DP_ATTACK, DP_HOLD, DP_DECAY, DP_LAG, DP_CUT, DP_RES, DP_FENV, DP_DRIVE, DP_FTYPE,
       DP_SEND1, DP_SEND2, DP_SEND3, DP_N };   /* DP_SEND3: MicroDexed-touch: a third send bus */
enum { DF_OFF, DF_LP, DF_HP, DF_BP, NDF };        /* a key's filter: off, 12 dB low-pass, high-pass, band-pass */
enum { FT_LP24, FT_LADDER, FT_LP12, FT_HP12, FT_BP12, FT_DYNAMIC, NFT };

/* the kit's parameter array: the track-wide values, then the keys. The order differs from LOOM-8's TP_* (the
 * drum engine uses the names only). */
enum {
    TP_A, TP_D, TP_S, TP_R,                         /* the kit's envelope: lag, attack, random, length */
    TP_CUT, TP_RES, TP_FENV, TP_KTRK, TP_FTYPE,     /* the kit's bus filter (FT_DYNAMIC): low cut, compression, drive, hi cut */
    TP_SEND1, TP_SEND2,
    TP_LEVEL, TP_PAN,
    TP_DRUM0,                                       /* the drum kit: 11 keys * DP_N */
    TP_DRUMX0 = TP_DRUM0 + 11 * DP_N,               /* the keys' second page of model knobs: 11 keys * DPX_N */
    TP_END = TP_DRUMX0 + 11 * 4,
    NTP = TP_END
};
#define TP_DRUM(s, k) (TP_DRUM0 + (s) * DP_N + (k))
#define DPX_N 4                                      /* knobs 5..8 of a key's model */
#define TP_DRUMX(s, j) (TP_DRUMX0 + (s) * DPX_N + (j))

/* ---- sample bank stand-in: no samples; every sample key is silent ---- */
typedef struct { uint32_t n; uint32_t rate; } smp_t;
typedef struct { int32_t w, s; } smp_cache_t;
static inline int smp_slots(void) { return 0; }
static inline const smp_t *smp_get(int i) { (void)i; return 0; }
#define smp_get_far smp_get
static inline void smp_cache_reset(smp_cache_t *c) { c->w = -1; c->s = 0; }
static inline int smp_play(smp_cache_t *c, const smp_t *s, int32_t *pos, float *fr, float inc, int dir,
                           int32_t lo, int32_t hi, float *t, int m)
{
    (void)c; (void)s; (void)pos; (void)fr; (void)inc; (void)dir; (void)lo; (void)hi; (void)t; (void)m;
    return 0;
}

/* ---- 909 stand-in: no 909 models; a 909 hit makes no sound ---- */
enum { D9_KICK, D9_SNARE, D9_TOM, D9_RIM, D9_CLAP, D9_CH, D9_OH, D9_RIDE, D9_CRASH, ND9 };
#define D9_F_SHORT 1
#define D9_F_LONG 2
typedef struct { uint8_t unused; } d909_t;
static inline void d909_start(d909_t *v, int which, const float *k, float semi, float lscale, int flags, uint32_t seed)
{
    (void)v; (void)which; (void)k; (void)semi; (void)lscale; (void)flags; (void)seed;
}
static inline int d909_render(d909_t *v, float *out, int n) { (void)v; (void)out; (void)n; return 0; }
