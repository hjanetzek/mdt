/*
 * lxr_engine.h - the drum voices of the LXR V2 firmware (Erica Synths) as
 * a block based engine: 6 synthesized voices on 7 tracks (BD, Tom 1, Tom 2,
 * snare/clap, cymbal, closed hi-hat, open hi-hat), mixed to stereo.
 * One engine per program (the LXR voices are globals).
 *
 * Copyright (C) 2012-2026 Erica Synths (the voices), MicroDexed-touch
 * contributors (this engine)
 * SPDX-License-Identifier: GPL-3.0-only (see LICENSE and NOTICE.md)
 */
#ifndef LXR_ENGINE_H_
#define LXR_ENGINE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LXR_ENGINE_BLOCK	64	// frames per lxr_engine_render() (the LXR's OUTPUT_DMA_SIZE)
#define LXR_ENGINE_TRACKS	7
#define LXR_ENGINE_NOTE		60	// the note that plays a voice at its tuned pitch

enum
{
	LXR_TRACK_DRUM1,	// bass drum
	LXR_TRACK_DRUM2,	// tom 1
	LXR_TRACK_DRUM3,	// tom 2
	LXR_TRACK_SNARE,	// snare / clap
	LXR_TRACK_CYMBAL,
	LXR_TRACK_HIHAT_CLOSED,
	LXR_TRACK_HIHAT_OPEN,	// the hi-hat voice; open and closed choke each other
};

// the voices with the LXR's init kit
void lxr_engine_init (void);

// a kit: the LXR's sound parameters (Parameters.h, PAR_*) in order, values 0..127
void lxr_engine_load_kit (const uint8_t *params, uint16_t count);

// one sound parameter (PAR_*, below END_OF_SOUND_PARAMETERS), value 0..127
void lxr_engine_set_parameter (uint16_t param, uint8_t value);
uint8_t lxr_engine_get_parameter (uint16_t param);

// starts a voice: velocity 1..127, note LXR_ENGINE_NOTE for the tuned pitch
void lxr_engine_trigger (uint8_t track, uint8_t velocity, uint8_t note);

// the next LXR_ENGINE_BLOCK frames, added (saturating) to left and right
void lxr_engine_render (int16_t *left, int16_t *right);

// test aid: the triggers per track since lxr_engine_init(), as text
// "bd=N tom1=N tom2=N snare=N cymbal=N hhc=N hho=N"
void lxr_engine_status (char *text, unsigned size);

#ifdef __cplusplus
}
#endif

#endif
