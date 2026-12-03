/* SPDX-License-Identifier: MPL-2.0 */
/* Stand-in for the few definitions loom_drumline.c needs from LOOM-8's synth.h, sample.h and d909.h, so that the
 * vendored drum engine builds without the rest of LOOM-8.
 *
 * - The parameter byte layout (DP_*, TP_*, DF_*, FT_*) is copied from LOOM-8's app/dsp/synth.h (MPL-2.0,
 *   Copyright (C) 2026 Charles Vestal), reduced to the entries the drum engine uses. Only the names matter: the
 *   engine addresses par[] symbolically.
 * - The sample bank (sample.h) is replaced by MicroDexed-touch's drum table (below). The 909 circuit models
 *   (d909.h) are the real ones.
 *
 * See synth_drums/NOTICE.md for the origin and licences of the files in this folder. */
#pragma once
#include <stdint.h>
#include "sd_flash.h"
#include "sample_rate.h"

#define SY_SR ((float)SAMPLE_RATE)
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

/* ---- sample bank: MicroDexed-touch's drum table (drum_config[]) ----
 * A "slot" is an entry of that table: 16-bit PCM at the engine's rate (SAMPLE_RATE), mono or interleaved stereo (stereo is mixed to mono here).
 * sd_smp_info (synth_drums.cpp) says what a slot holds right now: 0 for a slot with no data (a custom slot that is not
 * loaded, or any slot in a build without the samples), so a sample key then plays nothing. The data is looked up on
 * every use, never kept: the user loads and unloads slots by hand. */
typedef struct { const int16_t *d; uint32_t n; uint32_t rate; int ch; } smp_t;   /* n: frames */
typedef struct { int32_t w, s; } smp_cache_t;                                       /* (unused: no windows to decode) */
extern int sd_smp_slots(void);
extern int sd_smp_info(int slot, const int16_t **d, uint32_t *frames, uint32_t *rate, int *channels);
SD_CODE static inline int smp_slots(void) { return sd_smp_slots(); }
SD_CODE static inline const smp_t *smp_get(int i)
{
    static smp_t cur;                                   /* (used at once, before the next smp_get) */
    return sd_smp_info(i, &cur.d, &cur.n, &cur.rate, &cur.ch) ? &cur : 0;
}
#define smp_get_far smp_get
SD_CODE static inline void smp_cache_reset(smp_cache_t *c) { c->w = -1; c->s = 0; }
/* m samples of the sample into out[], from position *ppos (+ fraction *pfr) in steps of inc, forwards (dir > 0) or
 * backwards, between lo and hi (frames); returns how many it made (fewer at the end). Linear interpolation. */
SD_CODE static inline int smp_play(smp_cache_t *c, const smp_t *s, int32_t *ppos, float *pfr, float inc, int dir,
                           int32_t lo, int32_t hi, float *out, int m)
{
    int32_t pos = *ppos, n = (int32_t)s->n;
    float fr = *pfr;
    const int16_t *b = s->d;
    const int st = s->ch == 2;
    int i;
    (void)c;
    if (hi > n)
        hi = n;
    if (lo < 0)
        lo = 0;
    for (i = 0; i < m; i++) {
        int32_t p1;
        float a, a1;
        if (pos < lo || pos >= hi)
            break;
        p1 = pos + 1 < n ? pos + 1 : pos;
        if (st) {
            a = (float)(b[2 * pos] + b[2 * pos + 1]) * 0.5f;
            a1 = (float)(b[2 * p1] + b[2 * p1 + 1]) * 0.5f;
        } else {
            a = (float)b[pos];
            a1 = (float)b[p1];
        }
        out[i] = (a + (a1 - a) * fr) * (1.0f / 32768.0f);
        if (dir > 0) {
            fr += inc;
            if (fr >= 1.0f) {
                int32_t w = (int32_t)fr;
                pos += w;
                fr -= (float)w;
            }
        } else {
            fr -= inc;
            if (fr < 0.0f) {                            /* floor of a small negative number */
                int32_t w = (int32_t)fr;
                if ((float)w > fr)
                    w--;
                pos += w;
                fr -= (float)w;
            }
        }
    }
    *ppos = pos;
    *pfr = fr;
    return i;
}

/* ---- MicroDexed-touch memory placement ----
 * On the Teensy 4 a plain `const` table lives in the fast RAM (DTCM), which is scarce. DL_FLASH puts a table into the
 * flash instead (read through the cache, so it costs a little speed). Large working buffers go to PSRAM (SD_EXT,
 * sd_flash.h), never to RAM2 (DMAMEM): MicroDexed-touch's RAM2 is nearly full. Elsewhere (the PC test harness) these
 * are empty. */
#if defined(__IMXRT1062__)
#define DL_FLASH __attribute__((section(".progmem")))   /* constant data in flash (was ".flashmem", the code's section) */
/* DL_COLD: code that runs once per hit (not per sample) runs from flash, which keeps the fast RAM's code area (ITCM,
 * handed out in 32 KB blocks) from growing a block */
#define DL_COLD  __attribute__((section(".flashmem"), noinline))
#else
#define DL_FLASH
#define DL_COLD
#endif

/* ---- the 909 models: 9W9's circuits (d909.h, GPL-3.0-only). Their cymbal samples are not part of this port:
 * d909_res_get stays 0, so the four sampler models (D9_CH .. D9_CRASH) stay silent and are not offered. ---- */
#include "d909.h"
