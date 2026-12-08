// SPDX-License-Identifier: GPL-3.0-only
// Synthesized drums for MicroDexed-touch, built on the drum engine of LOOM-8
// (github.com/charlesvestal/fm1-loom, MPL-2.0 / MIT, see NOTICE.md in this folder).
//
// One self-contained AudioStream: voices, envelopes, per-key filters and drive are rendered from update(). Nothing is
// driven from loop(), and no other object is needed. The class header does not expose any LOOM-8 type or macro.
// Memory (Teensy 4.1): the kit, the voices and the queue (about 3 KB) live in PSRAM, the strings' and the 909 voices'
// buffers too (5 KB, loom_drumline.c); the object itself is a few dozen bytes of RAM1. Without a PSRAM chip the drums
// stay silent and the page shows defaults (see sd_flash.h; SYNTH_DRUMS_STATE_IN_RAM1 keeps it all in RAM1).
//
//   AudioSynthDrums drums;                         // one instance only (the engine shares a few buffers)
//   AudioConnection c1(drums, 0, mixerL, ch);          // output 0 = left, output 1 = right
//   AudioConnection c2(drums, 1, mixerR, ch);          // output 2 = reverb send, 3 = delay 1 send, 4 = delay 2 send (mono)
//   drums.noteOn(0, 100);                              // key 0 = kick of the default kit, velocity 1..127
//
// Threads: noteOn / noteOff / choke may be called from the main loop, MIDI callbacks or a timer interrupt (they go
// through a small queue that update() drains). The set*() functions write single bytes and are meant for the main
// loop; the engine reads them when a key is hit or once per 64 samples.
#pragma once
#include <Arduino.h>
#include <Audio.h>
#include "sd_flash.h"   // SD_CODE: even the small inline functions below run from flash (one not inlined would be in RAM1)

class AudioSynthDrums : public AudioStream {
public:
  static constexpr uint8_t kKeys = 11;        // keys, each one a drum model with its own settings
  static constexpr uint8_t kModels = 30;      // models you can pick: index 0..kModels-1 (see modelName())
  static constexpr uint8_t kKnobs = 8;        // knobs per model (a model uses 3 to 8 of them)

  // How a key plays.
  enum PlayMode : uint8_t { ONE_SHOT, GATED, LOOP, CHOKE_1, CHOKE_2, CHOKE_3 };

  // Per-key settings other than the model's own knobs (all 0..127 unless noted).
  enum KeyParam : uint8_t {
    P_RANDOM,       // random variation of the knobs on every hit
    P_PAN,          // 64 = centre
    P_VOLUME,       // 76 = 0 dB
    P_MODE,         // PlayMode
    P_ATTACK,       // fade-in
    P_HOLD,
    P_DECAY,        // 127 = the model's own length
    P_LAG,          // delay before the hit, 0..60 ms
    P_CUTOFF,       // key filter cutoff, 127 = open
    P_RESONANCE,
    P_FILTER_ENV,   // envelope reach on the cutoff, 64 = none
    P_DRIVE,        // key drive (tanh shaped)
    P_FILTER_TYPE,  // 0 off, 1 low-pass, 2 high-pass, 3 band-pass
    P_SEND_REVERB,  // level into output 2 (the reverb send)
    P_SEND_DELAY1,  // level into output 3 (the delay 1 send)
    P_SEND_DELAY2,  // level into output 4 (the delay 2 send)
    kKeyParams
  };

  AudioSynthDrums();
  virtual void update() override;

  // ---- playing ----
  void noteOn(uint8_t key, uint8_t velocity, int8_t semitones = 0);
  void noteOff(uint8_t key);                  // matters for GATED and LOOP keys
  void choke();                               // silence everything quickly

  // ---- sound ----
  void setModel(uint8_t key, uint8_t model);                  // also loads the model's default knobs
  void setKnob(uint8_t key, uint8_t knob, uint8_t value);     // knob 0..7, value 0..127
  void setKeyParam(uint8_t key, KeyParam param, uint8_t value);
  void loadDefaultKit();                                      // LOOM-8's default kit on the 11 keys, notes included
  void setNote(uint8_t key, uint8_t note);                    // the MIDI note that plays the key (0..127)

  // ---- reading back (for a UI) ----
  uint8_t model(uint8_t key) const;
  uint8_t knob(uint8_t key, uint8_t knob) const;
  uint8_t keyParam(uint8_t key, KeyParam param) const;
  SD_CODE_INLINE uint8_t note(uint8_t key) const { return key < kKeys ? notes_[key] : 0; }
  static uint8_t defaultNote(uint8_t key);                    // the default map: General MIDI drums (36 kick, 38 snare, 42 closed hat ...)
  // The sample model's first knob is a slot of MicroDexed-touch's drum table. The kit also remembers the NAME of the
  // sample it was made with (up to kSampleNameLen letters), so the page can say when the slot holds something else.
  static constexpr uint8_t kSampleModel = 25;   // the model number of "sample"; 26..29 are the 909 cymbals (they play a sample too)
  // Which knob of a model is a slot of MicroDexed-touch's drum table: 0 for "sample", 4 (the fifth) for the 909
  // cymbals, -1 for a model without a sample.
  SD_CODE_INLINE static int8_t sampleKnob(uint8_t model) { return model == kSampleModel ? 0 : model > kSampleModel && model < kModels ? 4 : -1; }
  static constexpr uint8_t kSampleNameLen = 16;
  const char* sampleName(uint8_t key) const;
  void setSampleName(uint8_t key, const char* name);
  SD_CODE_INLINE uint8_t hitCount(uint8_t key) const { return key < kKeys ? hits_[key] : 0; }   // +1 on every noteOn (wraps), for activity lights
  uint8_t lastHit(uint8_t key) const;         // 255 = just hit with full velocity; the UI lets it fall

  // ---- waveform preview (for the page) ----
  // A key's sound as it is set now (one-shot, no lag, velocity 100), rendered in the background by update() (two
  // blocks per audio block, a 2 s sound in about 1 s) with its own voice: nothing that plays is touched.
  void requestPreview(uint8_t key);
  uint32_t previewVersion() const;            // changes each time a requested preview is finished
  // The finished preview, its silent end trimmed, as w columns (w <= 255): the highest and lowest value in each, scaled
  // so that the loudest is +-127. False while none is finished (or one is being made).
  bool previewColumns(uint8_t w, int8_t* hi, int8_t* lo) const;

  // ---- model information ----
  static const char* modelName(uint8_t model);                // "kick", "x snare", "sophie", ...
  static uint8_t knobCount(uint8_t model);
  static const char* knobName(uint8_t model, uint8_t knob);   // "" for an unused knob
  // How a knob is best shown (display and editing only: the stored value, and what the engine reads, do not change).
  //   KK_BAR      a plain 0..127 bar
  //   KK_LIST     a choice of names: sophie's and clang's MODEL, the 909 shapes and the 909 tom's size
  //   KK_TOGGLE   off / on: the sample's reverse
  //   KK_SIGNED   0..127 around 64 = none: sophie's and clang's sweep (shown -64..+63)
  //   KK_SEMI     semitones around 64 = the original pitch (shown -24..+24): the sample's pitch
  //   KK_PERCENT  0..99 %: the sample's start
  enum KnobKind : uint8_t { KK_BAR, KK_LIST, KK_TOGGLE, KK_SIGNED, KK_SEMI, KK_PERCENT };
  static KnobKind knobKind(uint8_t model, uint8_t knob);
  // KK_LIST / KK_TOGGLE: the number of choices (the editor runs 0..steps-1); 0 for any other kind
  static uint8_t knobSteps(uint8_t model, uint8_t knob);
  // KK_LIST / KK_TOGGLE: the choice the engine hears for a stored value (an old kit may hold a number past the list: sophie
  // wraps it, clang masks it, the 909 lists stop at the last choice, the toggle is on for an odd number), and the value to
  // store for a choice (the index, or 0 / 127 for the toggle).
  static uint8_t knobIndex(uint8_t model, uint8_t knob, uint8_t value);
  static uint8_t knobValue(uint8_t model, uint8_t knob, uint8_t index);
  // KK_LIST / KK_TOGGLE: the choice's name ("fuse", "on", ...), up to 6 letters; "" for any other kind
  static const char* knobChoice(uint8_t model, uint8_t knob, uint8_t index);
  // KK_SIGNED / KK_SEMI / KK_PERCENT: the number to show for a stored value (-64..63, -24..24 or 0..99)
  static int16_t knobShown(uint8_t model, uint8_t knob, uint8_t value);
  static const char* keyName(uint8_t key);                    // the default kit's names: "kick", "snare", ...
  static float keySeconds(uint8_t value);                     // P_ATTACK / P_HOLD / P_DECAY in seconds, as the engine hears it
  static float cutoffHz(uint8_t value);                       // P_CUTOFF in Hz

  // ---- cost (CPU cycles of update(), since boot or resetStats()) ----
  SD_CODE_INLINE uint32_t maxCycles() const { return maxCycles_; }
  SD_CODE_INLINE uint32_t lastCycles() const { return lastCycles_; }
  SD_CODE_INLINE void resetStats() { maxCycles_ = 0; }

  struct Impl;                                // (opaque: defined in synth_drums.cpp, which places it in PSRAM)

private:
  Impl* impl_ = nullptr;                      // in PSRAM (synth_drums.cpp); null: no PSRAM, everything does nothing

  volatile uint8_t hits_[kKeys] = {};
  uint8_t notes_[kKeys] = {};                 // per key; two keys may share a note
  volatile uint32_t lastCycles_ = 0;
  volatile uint32_t maxCycles_ = 0;
};

#ifdef SYNTH_DRUMS_DEBUG
// Development aid: update() cost per model while one voice sounds; false if the model had no such blocks. Resets it.
bool synth_drums_debug_model_stats(uint8_t model, uint32_t* n, uint32_t* avg, uint32_t* max);
#endif
