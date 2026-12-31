/* sm_engine.h -- the C side's view of the PicoFaceSM engine (sm_engine.cpp): the Solina object and
 * its ensemble's delay lines in the plugin's memory, its parameters in natural units (switches 0/1,
 * levels and depths in %, times in s, rates and the ensemble tone in Hz, the voicing in semitones),
 * its programs, its key limit.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SM_ENGINE_H
#define SM_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SM_ENGINE_CHUNK 16   /* sm_engine_render() renders exactly this many frames (the engine's block) */
#define SM_ENGINE_PARAMS 26  /* the engine's (SOLINA_PARAM_COUNT) */
#define SM_ENGINE_KEYS 26    /* not an engine parameter: the key limit (1..49) */
#define SM_ENGINE_MAX_KEYS 49

/* how a parameter's natural value maps onto the engine's 0..1 */
enum {
    SM_K_SWITCH = 0,   /* 0 / 1 */
    SM_K_PCT,          /* 0..100 % */
    SM_K_LIN,          /* lo..hi, linear */
    SM_K_LOG,          /* lo..hi, exponential (the engine's times and rates) */
    SM_K_KEYS,         /* the key limit, 1..49 */
};

size_t sm_engine_bytes(float sample_rate);           /* the Solina object and its ensemble's lines */
void *sm_engine_init(void *mem, float sample_rate);  /* mem: sm_engine_bytes(), 16-byte aligned; program 0 */

void sm_engine_render(void *e, float *l, float *r);  /* SM_ENGINE_CHUNK frames, writes */
int sm_engine_active(const void *e);                 /* keys sounding (their envelopes run) */

void sm_engine_note_on(void *e, uint8_t note);       /* folded into the keyboard's 36..84, as the instrument */
void sm_engine_note_off(void *e, uint8_t note);
void sm_engine_all_notes_off(void *e);
void sm_engine_reset(void *e);
void sm_engine_bend(void *e, float semitones);       /* clamped to +-12 */
void sm_engine_cc(void *e, uint8_t cc, uint8_t value);   /* the instrument's CC map, 7, 64, 120, 121, 123 */

/* id: an engine parameter (SolinaParam) or SM_ENGINE_KEYS; values in natural units */
void sm_engine_set(void *e, int id, float value);
float sm_engine_get(const void *e, int id);
/* the mapping of parameter id (const: e not needed); 0: no such parameter */
int sm_engine_range(int id, int *kind, float *lo, float *hi);

uint32_t sm_engine_programs(void);
const char *sm_engine_program_name(uint32_t p);
void sm_engine_program(void *e, uint32_t p);   /* every engine parameter (the key limit stays) */

#ifdef __cplusplus
}
#endif

#endif
