/* md_engine.h -- the C side's view of the PicoFaceMD engine (md_engine.cpp): the Moog object and its
 * effects' lines in the plugin's memory, its parameters in their natural units (the panel's
 * markings: knobs 0..10, Tune -5..+5, Cutoff -4..+4, Frequency -7..+7, switches 0/1, rotary
 * switches 0..positions-1), its programs.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef MD_ENGINE_H
#define MD_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MD_ENGINE_CHUNK 16   /* md_engine_render() renders at most this many frames */

/* the engine's parameter kinds (the engine's MoogParamType) */
enum { MD_T_CONT = 0, MD_T_BIPOLAR, MD_T_SWITCH, MD_T_ENUM };

/* the engine's parameter count (MOOG_PARAM_COUNT) and the one parameter the plugin leaves out:
 * the bend range (amyx's hosts bend in semitones) */
#define MD_ENGINE_PARAMS 62
#define MD_ENGINE_BEND_RANGE 7
/* not an engine parameter: the delay/reverb switch (Moog::setDelayReverb) */
#define MD_ENGINE_DELAY_REVERB 100

size_t md_engine_bytes(float sample_rate);           /* the Moog object and its effects' lines */
void *md_engine_init(void *mem, float sample_rate);  /* mem: md_engine_bytes(), 16-byte aligned */

void md_engine_render(void *e, float *l, float *r, uint32_t n);   /* n <= MD_ENGINE_CHUNK, writes */
int md_engine_active(const void *e);     /* the voice sounds (its loudness contour runs) */
int md_engine_fx(const void *e);         /* the effects section runs (a longer tail) */

void md_engine_note_on(void *e, uint8_t note);
void md_engine_note_off(void *e, uint8_t note);
void md_engine_all_notes_off(void *e);
void md_engine_reset(void *e);
void md_engine_bend(void *e, float semitones);       /* clamped to +-12 (the engine's most) */
void md_engine_cc(void *e, uint8_t cc, uint8_t value);   /* the engine's CC table, 64, 121 */

/* id: an engine parameter (MoogParam) or MD_ENGINE_DELAY_REVERB; values in natural units */
void md_engine_set(void *e, int id, float value);
float md_engine_get(const void *e, int id);

/* the engine's descriptor of parameter id (const: e not needed) */
int md_engine_type(int id);
int md_engine_steps(int id);
float md_engine_scale(int id);
const char *md_engine_label(int id, int step);   /* a rotary switch's position name, NULL: none */
uint8_t md_engine_cc_of(int id);                 /* its MIDI CC, 0xFF: none */

uint32_t md_engine_programs(void);
const char *md_engine_program_name(uint32_t p);
void md_engine_program(void *e, uint32_t p);

#ifdef __cplusplus
}
#endif

#endif
