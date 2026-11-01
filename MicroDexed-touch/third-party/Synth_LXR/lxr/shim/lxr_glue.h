/*
 * lxr_glue.h - what the LXR voices use from the rest of the LXR firmware
 * (sequencer, MIDI parser, front panel, faders), declared for the MDT
 * engine (src/lxr_engine.c), which defines it. The firmware headers the
 * voices include (shim/) all include this one. Not part of the LXR firmware.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef LXR_GLUE_H_
#define LXR_GLUE_H_

#include "stm32f7xx_hal.h"
#include "Soundengine/MIDI/MidiMessages.h"
#include "Parameters.h"

// sequencer.h
#define SEQ_DEFAULT_NOTE 60
uint16_t seq_getBpm (void);
void seq_setMute (uint8_t trackNr, uint8_t isMuted);

// MidiParser.h: the parameter setter (CC/NRPN values to voice parameters)
void midiParser_ccHandler (MidiMsg msg, uint8_t updateOriginalValue, uint8_t isFloatModulator, float v);
float midiParser_calcDetune (uint8_t value);

// frontPanelParser_ui.h, menu.h
#ifndef CC_2
#define CC_2 0xd6		// for parameters above 127
#endif
extern uint8_t activeParameters[NUM_PARAMS];	// the kit's parameter values (0..127)
extern uint8_t menu_activePage;
#define FX_MODE_PAGE 0xFF		// the LXR's FX page: never active
uint8_t menu_getSubPage (void);
void menu_switchSubPage (uint8_t subPageNr, uint8_t toggle);

// IO/adcPots.h: the channel faders (the LXR's front panel)
float adc_getFaderVolume (uint8_t idx);

#endif
