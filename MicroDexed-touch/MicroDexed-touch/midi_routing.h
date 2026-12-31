#pragma once
// ============================================================================
//  midi_routing.h : which internal instrument a MIDI message is for
//  (included once, by MicroDexed-touch.ino)
// ============================================================================
#include "config.h"
#include "engines.h"

// ---------------------------------------------------------------------------
//  Routing to the internal instruments (see MidiInstrument in config.h)
//
//  Every handler sets the target for the time of its call: MIDI_INST_NONE
//  (by MIDI channel) or the one instrument of a virtual device. The checks
//  below ask midi_for(instrument, channel matches). A handler called from an
//  interrupt (the sequencer) sets and restores its own target, so the main
//  loop always sees its own.
// ---------------------------------------------------------------------------
static volatile uint8_t s_midi_target = MIDI_INST_NONE;

struct MidiTargetScope {
  uint8_t saved;
  explicit MidiTargetScope(uint8_t device) {
    saved = s_midi_target;
    // (an upstream VSC id: the plugin slot holding its engine, else no one: engines.h)
    s_midi_target = (device >= MIDI_DEVICE_INSTRUMENT_BASE) ? engine_midi_target((uint8_t)(device - MIDI_DEVICE_INSTRUMENT_BASE)) : (uint8_t)MIDI_INST_NONE;
  }
  ~MidiTargetScope() { s_midi_target = saved; }
};

// this instrument takes the message: the targeted one, or by channel
static inline bool midi_for(uint8_t instrument, bool channelMatch)
{
  const uint8_t t = s_midi_target;
  return (t == MIDI_INST_NONE) ? channelMatch : t == instrument;
}

static inline bool midi_targeted(void) { return s_midi_target != MIDI_INST_NONE; }
