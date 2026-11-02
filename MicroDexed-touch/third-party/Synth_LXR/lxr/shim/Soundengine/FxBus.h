/*
 * FxBus.h - the LXR FX bus is not ported yet: its state only, as used by
 * the voices and the parameter table. Not part of the LXR firmware.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef LXR_SHIM_FXBUS_H_
#define LXR_SHIM_FXBUS_H_

#include "lxr_glue.h"
#include "Soundengine/config.h"
#include "Soundengine/DSPAudio/Oscillator.h"

#define USE_REVERB 0

enum FxTypeEnum
{
	FX_OFF,
	FX_DISTORTION,
	FX_RING,
	FX_COMPRESSOR,
	FX_DELAY,
};

typedef struct { uint8_t distortionType; } MasterDistortion;
typedef struct { OscInfo osc; } Ringmod;
typedef struct { uint8_t ratio; } Compressor;
typedef struct { uint8_t delayType; } Delay;

typedef struct FxStruct
{
	uint8_t fxType;
	uint8_t audioRouting;
	float dryWet;
	float parameter[4];
	MasterDistortion distortion;
	Ringmod ringmod;
	Compressor compressor;
	Delay delay;
} FxBus;

extern FxBus fxBus;

void FxBus_init (void);
// as the LXR's FX_OFF: the FX bus (interleaved stereo) added to the output
void FxBus_process (int16_t *fxBuffer, int32_t *outL, int32_t *outR, int32_t *outL2, int32_t *outR2, uint32_t size);

// the setters the parameter setter calls (MidiParserCC.c); no effect yet
void FxBus_setParameter (uint8_t idx, float value);
void FxBus_updateParameter (void);
void FxBus_prepareFxChange (void);
void Ringmod_setWave (Ringmod *rm, uint8_t w);
void Compressor_setRatio (Compressor *c, uint8_t r);

#endif
