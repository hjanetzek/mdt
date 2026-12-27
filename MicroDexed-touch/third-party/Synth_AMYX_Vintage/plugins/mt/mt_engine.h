/* mt_engine.h -- the C side's view of the PicoFaceMT engine (mt_engine.cpp): the tape replay
 * engine in the plugin's memory, its parameters in natural units (%, cents, ms, s, the track
 * position 0..2), its bank of tapes (names, files, sizes; their PCM comes from the plugin), the
 * tape of each track, the voice limit.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef MT_ENGINE_H
#define MT_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MT_ENGINE_CHUNK 32     /* mt_engine_render() renders exactly this many frames (the engine's control block) */
#define MT_ENGINE_PARAMS 14    /* the engine's (mello::kNumParams) */
#define MT_ENGINE_TRACKS 3
#define MT_ENGINE_MAX_TAPES 16 /* mello::kBankMax */
#define MT_ENGINE_TAPE_A 100   /* not engine parameters: the tapes on tracks A, B, C (bank index) */
#define MT_ENGINE_VOICES 103   /* the voice limit, 1..16 */
#define MT_ENGINE_MAX_VOICES 16

/* how a parameter's natural value maps onto the engine's 0..1 */
enum {
    MT_K_PCT = 0,   /* 0..100 % */
    MT_K_LIN,       /* lo..hi, linear */
    MT_K_LOG,       /* lo..hi, exponential (the engine's times) */
    MT_K_SWITCH,    /* 0 / 1 */
    MT_K_INDEX,     /* a stepped value lo..hi (tapes, voices) */
};

size_t mt_engine_bytes(void);
void *mt_engine_init(void *mem, float sample_rate);   /* mem: mt_engine_bytes(), 16-byte aligned */

void mt_engine_render(void *e, float *out);   /* MT_ENGINE_CHUNK mono frames, writes */
int mt_engine_active(const void *e);          /* voices sounding */

void mt_engine_note_on(void *e, uint8_t note, uint8_t velocity);
void mt_engine_note_off(void *e, uint8_t note);
void mt_engine_all_notes_off(void *e);
void mt_engine_reset(void *e);                /* every voice off, the pedal up, the bend centred */
void mt_engine_bend(void *e, float semitones);   /* clamped to +-12 */
void mt_engine_cc(void *e, uint8_t cc, uint8_t value);   /* the instrument's CC map (3, 7, 12, 13, 64, 71..74, 120, 123) */

/* id: an engine parameter (mello::Param), MT_ENGINE_TAPE_A + track or MT_ENGINE_VOICES; natural units */
void mt_engine_set(void *e, int id, float value);
float mt_engine_get(const void *e, int id);
/* the mapping of parameter id (const: e not needed); 0: no such parameter */
int mt_engine_range(int id, int *kind, float *lo, float *hi);

/* the bank (const) */
uint32_t mt_engine_tapes(void);
const char *mt_engine_tape_name(uint32_t i);
const char *mt_engine_tape_file(uint32_t i);      /* its file name in MELLOTRON/ */
uint32_t mt_engine_tape_samples(uint32_t i);      /* its length in int16 samples */
/* the instance's tapes: the PCM of bank tape i (or NULL), whether a voice plays it */
void mt_engine_set_pcm(void *e, uint32_t i, const int16_t *pcm);
const int16_t *mt_engine_pcm(const void *e, uint32_t i);
int mt_engine_tape_in_use(const void *e, uint32_t i);
int mt_engine_track_tape(const void *e, int track);

#ifdef __cplusplus
}
#endif

#endif
