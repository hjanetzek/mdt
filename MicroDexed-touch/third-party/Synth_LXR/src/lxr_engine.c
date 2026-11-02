/*
 * lxr_engine.c - the LXR V2 drum voices (../lxr, see README.md) as an
 * engine: the voice sources are compiled here as one unit, the block loop
 * follows the LXR's mixer_calcNextSampleBlock() (mixer.c) with one stereo
 * output instead of two DACs and without the FX bus. Kits are parameter
 * values (0..127, the LXR's activeParameters), set through the LXR's
 * parameter setter (midiParser_ccHandler(), MidiParserCC.c) as the LXR's
 * preset_morph_tick() (presetManager.c) does; the velocity and LFO targets
 * as indices into the LXR's modTargets table (Cc2Text.c), as its front panel
 * (preset_sendDrumsetParameters(), CortexParser.c). Parameter names, ranges
 * and pages come from the LXR's menu tables (MenuData.c, menuPages.h).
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
#include "menu/MenuData.c"
#include "menu/Cc2Text.c"
#include "menu/menuPages.h"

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
static uint8_t paramName[END_OF_SOUND_PARAMETERS];	// NamesEnum per parameter (0: none)
static void initParamNames (void);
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

	paramToModTargetInit ();
	initParamNames ();

	lxr_engine_load_init_kit ();
}

// a velocity or LFO modulation target: value is an index into modTargets
static int setModTarget (uint16_t param, uint8_t value)
{
	ModulationNode *node;
	if (param >= PAR_VEL_DEST_1 && param < PAR_VEL_DEST_1 + 6)
	{
		node = &velocityModulators[param - PAR_VEL_DEST_1];
	}
	else if (param >= PAR_TARGET_LFO1 && param < PAR_TARGET_LFO1 + 6)
	{
		static Lfo *const lfos[6] = {&voiceArray[0].lfo, &voiceArray[1].lfo, &voiceArray[2].lfo,
					     &snareVoice.lfo, &cymbalVoice.lfo, &hatVoice.lfo};
		node = &lfos[param - PAR_TARGET_LFO1]->modTarget;
	}
	else
	{
		return 0;
	}

	if (value >= getNumModTargets ())
	{
		value = 0;
	}
	activeParameters[param] = value;
	modNode_setDestination (node, modTargets[value].param);

	return 1;
}

void lxr_engine_set_parameter (uint16_t param, uint8_t value)
{
	uint8_t min, max;
	lxr_engine_param_range (param, &min, &max);
	if (param >= END_OF_SOUND_PARAMETERS || value < min || value > max)
	{
		return;
	}

	if (setModTarget (param, value))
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

static int isModTarget (uint16_t param)
{
	return    (param >= PAR_VEL_DEST_1 && param < PAR_VEL_DEST_1 + 6)
	       || (param >= PAR_TARGET_LFO1 && param < PAR_TARGET_LFO1 + 6);
}

void lxr_engine_load_kit (const uint8_t *params, uint16_t count)
{
	// the targets last: a target takes the value its parameter has then
	// (modNode_setDestination()); missing parameters are 0 (as the LXR's
	// preset_readDrumsetData())
	for (int targets = 0; targets <= 1; targets++)
	{
		for (uint16_t i = 0; i < END_OF_SOUND_PARAMETERS; i++)
		{
			if (isModTarget (i) == targets)
			{
				lxr_engine_set_parameter (i, i < count ? params[i] : 0);
			}
		}
	}
}

void lxr_engine_get_kit (uint8_t *params, uint16_t count)
{
	for (uint16_t i = 0; i < count; i++)
	{
		params[i] = i < END_OF_SOUND_PARAMETERS ? activeParameters[i] : 0;
	}
}

uint16_t lxr_engine_kit_size (void)
{
	return END_OF_SOUND_PARAMETERS;
}

void lxr_engine_load_init_kit (void)
{
	// the LXR's init kit: the name (8 bytes), then the sound parameters
	lxr_engine_load_kit (initKit + 8, INIT_KIT_SIZE - 8);
}

void lxr_engine_midi_cc (uint8_t cc, uint8_t value)
{
	// as the LXR's MIDI implementation (midiParser_ccHandler()): CC n is the
	// parameter n-1, NRPN n (CC 99, 98, then 6) the parameter 128+n; CC 0
	// (bank select) and the mod wheel do not set parameters
	static uint16_t nrpn;
	switch (cc)
	{
	case NRPN_COARSE:
		nrpn = (nrpn & 0x7F) | (value & 0x7F) << 7;
		break;

	case NRPN_FINE:
		nrpn = (nrpn & ~0x7F) | (value & 0x7F);
		break;

	case NRPN_DATA_ENTRY_COARSE:
		lxr_engine_set_parameter (128 + nrpn, value);
		break;

	case CC_BANK_CHANGE:
	case CC_MOD_WHEEL:
		break;

	default:
		lxr_engine_set_parameter (cc - 1, value);
		break;
	}
}

// ---- parameter info, from the LXR's menu tables ----

// the name of each parameter: from the voice pages, then the mod targets
static void initParamNames (void)
{
	memset (paramName, 0, sizeof paramName);
	for (uint8_t page = 0; page < LXR_ENGINE_PAGES; page++)
	{
		for (uint8_t sub = 0; sub < LXR_ENGINE_SUB_PAGES; sub++)
		{
			const Page *p = &menuPages[page][sub];
			const uint8_t top[8] = {p->top1, p->top2, p->top3, p->top4, p->top5, p->top6, p->top7, p->top8};
			const uint16_t bot[8] = {p->bot1, p->bot2, p->bot3, p->bot4, p->bot5, p->bot6, p->bot7, p->bot8};
			for (uint8_t slot = 0; slot < 8; slot++)
			{
				if (   bot[slot] != PAR_NONE && bot[slot] < END_OF_SOUND_PARAMETERS
				    && top[slot] != TEXT_EMPTY && top[slot] != TEXT_SKIP && !paramName[bot[slot]])
				{
					paramName[bot[slot]] = top[slot];
				}
			}
		}
	}
	for (uint8_t i = 1; i < getNumModTargets (); i++)
	{
		if (modTargets[i].param < END_OF_SOUND_PARAMETERS && !paramName[modTargets[i].param])
		{
			paramName[modTargets[i].param] = modTargets[i].nameIdx;
		}
	}
}

uint16_t lxr_engine_page_param (uint8_t page, uint8_t subPage, uint8_t slot)
{
	if (page >= LXR_ENGINE_PAGES || subPage >= LXR_ENGINE_SUB_PAGES || slot >= 8)
	{
		return 0;
	}
	const Page *p = &menuPages[page][subPage];
	const uint16_t bot[8] = {p->bot1, p->bot2, p->bot3, p->bot4, p->bot5, p->bot6, p->bot7, p->bot8};
	const uint8_t top[8] = {p->top1, p->top2, p->top3, p->top4, p->top5, p->top6, p->top7, p->top8};

	return top[slot] == TEXT_SKIP || bot[slot] >= END_OF_SOUND_PARAMETERS ? 0 : bot[slot];
}

const char *lxr_engine_param_name (uint16_t param, uint8_t kind)
{
	if (param >= END_OF_SOUND_PARAMETERS || !paramName[param])
	{
		return "";
	}
	const Name *name = &valueNames[paramName[param]];
	switch (kind)
	{
	case LXR_NAME_SHORT:	return shortNames[name->shortName];
	case LXR_NAME_CATEGORY:	return catNames[name->category];
	default:		return longNames[name->longName];
	}
}

void lxr_engine_param_range (uint16_t param, uint8_t *min, uint8_t *max)
{
	*min = 0;
	*max = 127;
	if (param >= END_OF_SOUND_PARAMETERS)
	{
		*max = 0;
		return;
	}

	const unsigned dtype = parameter_dtypes[param];
	switch (dtype & 0xFF)
	{
	case DTYPE_0B255:	*max = 255;	break;
	case DTYPE_ON_OFF:
	case DTYPE_0b1:		*max = 1;	break;
	case DTYPE_1B16:	*min = 1; *max = 16;	break;
	case DTYPE_0B15:	*max = 15;	break;
	case DTYPE_1B64:	*min = 1; *max = 64;	break;
	case DTYPE_0B100:	*max = 100;	break;
	case DTYPE_VOICE_LFO:	*min = 1; *max = 6;	break;
	case DTYPE_TARGET_SELECTION_VELO:
	case DTYPE_TARGET_SELECTION_LFO:
	case DTYPE_AUTOM_TARGET:
		*max = getNumModTargets () - 1;
		break;
	case DTYPE_MENU:
		*max = getMaxEntriesForMenu (dtype >> 8) - 1;
		break;
	default:
		break;
	}
}

uint8_t lxr_engine_param_kind (uint16_t param)
{
	if (param >= END_OF_SOUND_PARAMETERS)
	{
		return LXR_KIND_NUMBER;
	}
	switch (parameter_dtypes[param] & 0xFF)
	{
	case DTYPE_PM63:		return LXR_KIND_SIGNED;
	case DTYPE_ON_OFF:
	case DTYPE_0b1:			return LXR_KIND_SWITCH;
	case DTYPE_MENU:
	case DTYPE_NOTE_NAME:
	case DTYPE_TARGET_SELECTION_VELO:
	case DTYPE_TARGET_SELECTION_LFO:
	case DTYPE_AUTOM_TARGET:	return LXR_KIND_TEXT;
	default:			return LXR_KIND_NUMBER;
	}
}

void lxr_engine_param_text (uint16_t param, uint8_t value, char *text, unsigned size)
{
	if (param >= END_OF_SOUND_PARAMETERS || size < 2)
	{
		if (size)
		{
			*text = '\0';
		}
		return;
	}

	static const char *const notes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	const unsigned dtype = parameter_dtypes[param];
	switch (dtype & 0xFF)
	{
	case DTYPE_MENU:
		{
			char name[4] = {0};
			getMenuItemNameForValue (dtype >> 8, value, name);
			snprintf (text, size, "%.3s", name);
		}
		break;

	case DTYPE_PM63:
		snprintf (text, size, "%+d", value - 63);
		break;

	case DTYPE_ON_OFF:
	case DTYPE_0b1:
		snprintf (text, size, "%s", value ? "on" : "off");
		break;

	case DTYPE_NOTE_NAME:
		if (value == 0)
		{
			snprintf (text, size, "-");		// no note override
		}
		else
		{
			snprintf (text, size, "%s%d", notes[value % 12], value / 12 - 1);
		}
		break;

	case DTYPE_TARGET_SELECTION_VELO:
	case DTYPE_TARGET_SELECTION_LFO:
	case DTYPE_AUTOM_TARGET:
		if (value == 0 || value >= getNumModTargets ())
		{
			snprintf (text, size, "off");
		}
		else
		{
			const Name *name = &valueNames[modTargets[value].nameIdx];
			snprintf (text, size, "%u %s", voiceFromModTargValue (value), shortNames[name->shortName]);
		}
		break;

	default:
		snprintf (text, size, "%u", value);
		break;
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
