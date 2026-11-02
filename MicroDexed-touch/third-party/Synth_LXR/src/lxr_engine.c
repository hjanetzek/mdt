/*
 * lxr_engine.c - the LXR V2 drum voices (../lxr, see README.md) as an
 * engine: the voice sources are compiled here as one unit, the block loop
 * follows the LXR's mixer_calcNextSampleBlock() (mixer.c) with one stereo
 * output instead of two DACs and without the FX bus. Kits are parameter
 * values (0..127, the LXR's activeParameters), set through the LXR's
 * parameter setter (midiParser_ccHandler(), MidiParserCC.c) as the LXR's
 * preset_morph_tick() (presetManager.c) does.
 *
 * Copyright (C) 2012-2026 Erica Synths (the voices), MicroDexed-touch
 * contributors (this engine)
 * SPDX-License-Identifier: GPL-3.0-only (see LICENSE and NOTICE.md)
 */

// needs -I ../lxr -I ../lxr/shim (library.json, the port's build files)
#include "Soundengine/DSPAudio/1PoleLp.c"
#include "Soundengine/DSPAudio/BufferTools.c"
#include "Soundengine/DSPAudio/CymbalVoice.c"
#include "Soundengine/DSPAudio/Decay.c"
#include "Soundengine/DSPAudio/distortion.c"
#include "Soundengine/DSPAudio/dither.c"
#include "Soundengine/DSPAudio/DrumVoice.c"
#include "Soundengine/DSPAudio/HiHat.c"
#include "Soundengine/DSPAudio/lfo.c"
#include "Soundengine/DSPAudio/modulationNode.c"
#include "Soundengine/DSPAudio/Oscillator.c"
#include "Soundengine/DSPAudio/random.c"
#include "Soundengine/DSPAudio/ResonantFilter.c"
#include "Soundengine/DSPAudio/SlopeEg2.c"
#include "Soundengine/DSPAudio/snapEg.c"
#include "Soundengine/DSPAudio/Snare.c"
#include "Soundengine/DSPAudio/squareRootLut.c"
#include "Soundengine/DSPAudio/transientGenerator.c"
#include "Soundengine/DSPAudio/transientTables.c"
#include "Soundengine/DSPAudio/wavetable.c"
#include "Soundengine/MIDI/ParameterArray.c"
#include "Soundengine/MIDI/MidiParserCC.c"
#include "Preset/initKit.c"

#include "lxr_engine.h"
#include <stdio.h>
#include <string.h>
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/FxBus.h"

// ---- what the voices use from the rest of the LXR firmware (lxr_glue.h) ----

FxBus fxBus;
uint8_t activeParameters[NUM_PARAMS];
uint8_t menu_activePage;
static uint8_t mutedTracks;		// bit per track
static uint32_t triggers[LXR_ENGINE_TRACKS];
float mixer_decimation_rate[7];
uint8_t mixer_audioRouting[6];
RNG_HandleTypeDef hrng;

uint32_t HAL_RNG_GetRandomNumber (RNG_HandleTypeDef *rng)
{
	// xorshift32, for the noise oscillators
	static uint32_t state = 2463534242u;
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return state;
}

uint16_t seq_getBpm (void)
{
	return 120;		// TODO: MDT's tempo, for the LFO sync
}

void seq_setMute (uint8_t trackNr, uint8_t isMuted)
{
	if (trackNr < LXR_ENGINE_TRACKS)
	{
		mutedTracks = isMuted ? mutedTracks | 1 << trackNr : mutedTracks & ~(1 << trackNr);
	}
}

uint8_t menu_getSubPage (void)
{
	return 0;
}

void menu_switchSubPage (uint8_t subPageNr, uint8_t toggle)
{
}

void FxBus_setParameter (uint8_t idx, float value)
{
	if (idx < 4)
	{
		fxBus.parameter[idx] = value;
	}
}

void FxBus_updateParameter (void)
{
}

void FxBus_prepareFxChange (void)
{
}

void Ringmod_setWave (Ringmod *rm, uint8_t w)
{
	rm->osc.waveform = w;
}

void Compressor_setRatio (Compressor *c, uint8_t r)
{
	c->ratio = r;
}

float adc_getFaderVolume (uint8_t idx)
{
	return 1.f;
}

// ---- the engine ----

static float decimationCount[6];
static int16_t decimationSample[6];

void lxr_engine_init (void)
{
	for (int i = 0; i < 6; i++)
	{
		mixer_decimation_rate[i] = 1;
		decimationCount[i] = 0;
		decimationSample[i] = 0;
		mixer_audioRouting[i] = MIXER_ROUTING_DAC1_STEREO;
	}
	mixer_decimation_rate[6] = 1;
	fxBus.fxType = FX_OFF;

	// as soundengine_init() (Soundengine.c)
	parameterArray_init ();
	for (int i = 0; i < 6; i++)
	{
		modNode_init (&velocityModulators[i]);
	}
	initDrumVoice ();
	Snare_init ();
	HiHat_init ();
	Cymbal_init ();

	mutedTracks = 0;
	memset (triggers, 0, sizeof triggers);

	// the LXR's init kit: the name (8 bytes), then the sound parameters
	lxr_engine_load_kit (initKit + 8, INIT_KIT_SIZE - 8);
}

void lxr_engine_set_parameter (uint16_t param, uint8_t value)
{
	if (param >= END_OF_SOUND_PARAMETERS || value > 127)
	{
		return;
	}

	activeParameters[param] = value;

	// as preset_morph_tick() (presetManager.c), with the parameter number
	// offset between the LXR's front panel and its sound engine
	MidiMsg msg = {0};
	if (param < 128)
	{
		msg.status = MIDI_CC;
		msg.data1 = (param + 1) & 0x7F;
	}
	else
	{
		msg.status = CC_2;
		msg.data1 = param - 128;
	}
	msg.data2 = value;
	midiParser_ccHandler (msg, 1, 0, 0.f);
}

uint8_t lxr_engine_get_parameter (uint16_t param)
{
	return param < END_OF_SOUND_PARAMETERS ? activeParameters[param] : 0;
}

void lxr_engine_load_kit (const uint8_t *params, uint16_t count)
{
	for (uint16_t i = 0; i < count && i < END_OF_SOUND_PARAMETERS; i++)
	{
		// TODO: velocity and LFO targets (PAR_VEL_DEST_1.., PAR_TARGET_LFO1..)
		// are indices into the LXR's modTargets table (menu/Cc2Text.c)
		if (   (i >= PAR_VEL_DEST_1 && i < PAR_VEL_DEST_1 + 6)
		    || (i >= PAR_TARGET_LFO1 && i < PAR_TARGET_LFO1 + 6))
		{
			activeParameters[i] = params[i];
			continue;
		}

		lxr_engine_set_parameter (i, params[i]);
	}
}

void lxr_engine_trigger (uint8_t track, uint8_t velocity, uint8_t note)
{
	if (track >= LXR_ENGINE_TRACKS || (mutedTracks & 1 << track))
	{
		return;
	}
	triggers[track]++;

	// as voiceControl_noteOn() (MidiVoiceControl.c)
	if (track < 3)
	{
		Drum_trigger (track, velocity, note);
	}
	else if (track == LXR_TRACK_SNARE)
	{
		Snare_trigger (velocity, note);
	}
	else if (track == LXR_TRACK_CYMBAL)
	{
		Cymbal_trigger (velocity, note);
	}
	else if (track <= LXR_TRACK_HIHAT_OPEN)
	{
		HiHat_trigger (velocity, track - LXR_TRACK_HIHAT_CLOSED, note);
	}
}

void lxr_engine_status (char *text, unsigned size)
{
	snprintf (text, size, "bd=%u tom1=%u tom2=%u snare=%u cymbal=%u hhc=%u hho=%u",
		  (unsigned) triggers[0], (unsigned) triggers[1], (unsigned) triggers[2], (unsigned) triggers[3],
		  (unsigned) triggers[4], (unsigned) triggers[5], (unsigned) triggers[6]);
}

// mixer_decimateBlock() (mixer.c): sample rate reduction per voice
static void decimate (uint8_t voice, int16_t *buffer)
{
	const float phaseInc = mixer_decimation_rate[voice] * mixer_decimation_rate[6];
	for (int i = 0; i < LXR_ENGINE_BLOCK; i++)
	{
		decimationCount[voice] += phaseInc;
		if (decimationCount[voice] >= 1.f)
		{
			decimationCount[voice] -= 1.f;
			decimationSample[voice] = buffer[i];
		}
		buffer[i] = decimationSample[voice];
	}
}

static void addPanned (const int16_t *data, float panL, float panR, int16_t *left, int16_t *right)
{
	for (int i = 0; i < LXR_ENGINE_BLOCK; i++)
	{
		left[i] = __SSAT (left[i] + (int32_t) (data[i] * panL), 16);
		right[i] = __SSAT (right[i] + (int32_t) (data[i] * panR), 16);
	}
}

void lxr_engine_render (int16_t *left, int16_t *right)
{
	modNode_resetTargets ();
	modNode_reassignVeloMod ();

	lfo_dispatchNextValue (&voiceArray[0].lfo);
	lfo_dispatchNextValue (&voiceArray[1].lfo);
	lfo_dispatchNextValue (&voiceArray[2].lfo);
	lfo_dispatchNextValue (&snareVoice.lfo);
	lfo_dispatchNextValue (&cymbalVoice.lfo);
	lfo_dispatchNextValue (&hatVoice.lfo);

	SVF_recalcFreq (&voiceArray[0].filter);
	SVF_recalcFreq (&voiceArray[1].filter);
	SVF_recalcFreq (&voiceArray[2].filter);
	SVF_recalcFreq (&snareVoice.filter);
	SVF_recalcFreq (&cymbalVoice.filter);
	SVF_recalcFreq (&hatVoice.filter);

	calcDrumVoiceAsync (0);
	calcDrumVoiceAsync (1);
	calcDrumVoiceAsync (2);
	Snare_calcAsync ();
	Cymbal_calcAsync ();
	HiHat_calcAsync ();

	int16_t data[LXR_ENGINE_BLOCK];
	for (uint8_t voice = 0; voice < 3; voice++)
	{
		calcDrumVoiceSyncBlock (voice, data, LXR_ENGINE_BLOCK);
		decimate (voice, data);
		addPanned (data, voiceArray[voice].triggeredPanL, voiceArray[voice].triggeredPanR, left, right);
	}

	Snare_calcSyncBlock (data, LXR_ENGINE_BLOCK);
	decimate (3, data);
	addPanned (data, snareVoice.triggeredPanL, snareVoice.triggeredPanR, left, right);

	Cymbal_calcSyncBlock (data, LXR_ENGINE_BLOCK);
	decimate (4, data);
	addPanned (data, cymbalVoice.triggeredPanL, cymbalVoice.triggeredPanR, left, right);

	HiHat_calcSyncBlock (data, LXR_ENGINE_BLOCK);
	decimate (5, data);
	addPanned (data, hatVoice.triggeredPanL, hatVoice.triggeredPanR, left, right);
}
