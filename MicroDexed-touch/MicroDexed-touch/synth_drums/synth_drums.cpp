// SPDX-License-Identifier: GPL-3.0-only
// See synth_drums.h. The drum engine itself is LOOM-8's (loom_drumline.c, see NOTICE.md).
#include "synth_drums.h"
#include "sd_flash.h"
#include "config.h"
#include "drums.h"
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];   // MicroDexed-touch's drum table (drumset.h)
#include <new>

extern "C" {
#include "loom_drumline.h"   // also pulls in loom_synth_shim.h (parameter layout, sample and 909 stand-ins)
}

namespace {

// The models offered, in the order of AudioSynthDrums' model index (saved kits store that index: new models go
// last). 
const uint8_t kModelId[AudioSynthDrums::kModels] = {
  DM_KICK, DM_SNARE, DM_HIHAT, DM_CLAP, DM_SHAKER, DM_TAMB, DM_RESO, DM_CONGA, DM_TOM, DM_FM,
  DM_XKICK, DM_XSNARE, DM_XHAT, DM_XCLAP, DM_XTOM, DM_XRIM, DM_XFM, DM_XNOISE,
  DM_CLANG, DM_SOPHIE,
  DM_909KICK, DM_909SNARE, DM_909TOM, DM_909RIM, DM_909CLAP,
  DM_SAMPLE,
  DM_909CH, DM_909OH, DM_909RIDE, DM_909CRASH                   // (new models go last: kits are saved by number)
};

// engine parameter (DP_*) for each KeyParam
const uint8_t kKeyParamDp[AudioSynthDrums::kKeyParams] = {
  DP_RANDOM, DP_PAN, DP_VOLUME, DP_MODE, DP_ATTACK, DP_HOLD, DP_DECAY, DP_LAG,
  DP_CUT, DP_RES, DP_FENV, DP_DRIVE, DP_FTYPE,
  DP_SEND2,   // P_SEND_REVERB: LOOM-8's default kit puts "a little room" on its second send
  DP_SEND1,   // P_SEND_DELAY1
  DP_SEND3    // P_SEND_DELAY2
};

enum CmdType : uint8_t { CMD_HIT, CMD_RELEASE, CMD_CHOKE };
struct Cmd { uint8_t type, key, velocity; int8_t semitones; };
constexpr uint8_t kQueueSize = 32;   // power of two

SD_CODE inline int16_t toS16(float x) {
  const float v = x * 32767.0f;
  return v > 32767.0f ? 32767 : (v < -32767.0f ? -32767 : (int16_t)v);
}

}  // namespace

#ifdef SYNTH_DRUMS_DEBUG
// Development aid: the cost of update() per model, counted only while exactly one voice sounds (play one key at a
// time), attributed to the model of the key hit last.
static uint8_t dbg_last_key = 0;
static uint32_t dbg_n[AudioSynthDrums::kModels], dbg_sum[AudioSynthDrums::kModels], dbg_max[AudioSynthDrums::kModels];
SD_CODE bool synth_drums_debug_model_stats(uint8_t model, uint32_t* n, uint32_t* avg, uint32_t* max) {
  if (model >= AudioSynthDrums::kModels || dbg_n[model] == 0) return false;
  *n = dbg_n[model];
  *avg = dbg_sum[model] / dbg_n[model];
  *max = dbg_max[model];
  dbg_n[model] = dbg_sum[model] = dbg_max[model] = 0;
  return true;
}
#endif

// The sample bank the engine plays from: MicroDexed-touch's drum table. (C hooks, see loom_synth_shim.h.)
extern "C" SD_CODE int sd_smp_slots(void) { return NUM_DRUMSET_CONFIG; }
extern "C" SD_CODE int sd_smp_info(int slot, const int16_t** d, uint32_t* frames, uint32_t* rate, int* channels) {
  if (slot < 0 || slot >= NUM_DRUMSET_CONFIG) return 0;
  const drum_config_t& c = drum_config[slot];
  const uint8_t* data = c.drum_data;                // (read once: the main loop may unload the slot)
  const uint32_t len = c.len;                       // 16-bit values; stereo is interleaved
  const uint8_t ch = c.numChannels == 2 ? 2 : 1;
  if (!data || len < ch) return 0;
  *d = reinterpret_cast<const int16_t*>(data);
  *frames = len / ch;
  *rate = 44100;
  *channels = ch;
  return 1;
}

// Everything the engine needs, in one block of the object.
struct AudioSynthDrums::Impl {
  uint8_t par[NTP];                                          // the kit's parameter bytes
  alignas(8) uint8_t engine[DRUMLINE_BYTES];                 // the engine's voices and filter state
  float l[AUDIO_BLOCK_SAMPLES], r[AUDIO_BLOCK_SAMPLES];      // render buffers
  float s1[AUDIO_BLOCK_SAMPLES], s2[AUDIO_BLOCK_SAMPLES], s3[AUDIO_BLOCK_SAMPLES];   // send buses: s2 -> reverb, s1 -> delay 1, s3 -> delay 2
  Cmd queue[kQueueSize];
  volatile uint8_t head, tail;

  drumline_t* dl() { return reinterpret_cast<drumline_t*>(engine); }

  void push(const Cmd& c);                    // defined below (out of the class: it is flash code)

  void drain() {
    while (tail != head) {
      const Cmd c = queue[tail];
      tail = (tail + 1) & (kQueueSize - 1);
      switch (c.type) {
        case CMD_HIT:
#ifdef SYNTH_DRUMS_DEBUG
          dbg_last_key = c.key;
#endif
          drumline_hit(dl(), c.key, c.velocity, c.semitones, 0, 0);
          break;
        case CMD_RELEASE: drumline_release(dl(), c.key); break;
        case CMD_CHOKE:   drumline_choke(dl()); break;
      }
    }
  }

  void loadModelDefaults(uint8_t key, uint8_t id) {
    par[TP_DRUM(key, DP_MODEL)] = id;
    for (uint8_t k = 0; k < 4; k++) {
      par[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[id][k];
      par[TP_DRUMX(key, k)] = DM_DEFAULT2[id][k];
    }
  }

  void loadDefaultKit();                      // defined below
};

SD_CODE void AudioSynthDrums::Impl::push(const Cmd& c) {
  uint32_t primask;                           // callable from the main loop and from interrupts
  __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask) :: "memory");
  const uint8_t next = (head + 1) & (kQueueSize - 1);
  if (next != tail) {                         // a full queue drops the newest command
    queue[head] = c;
    head = next;
  }
  __asm__ volatile("msr primask, %0" :: "r"(primask) : "memory");
}

SD_CODE void AudioSynthDrums::Impl::loadDefaultKit() {
  memset(par, 0, sizeof par);
  for (uint8_t s = 0; s < DL_NSOUND; s++)
    for (uint8_t k = 0; k < DP_N; k++)
      par[TP_DRUM(s, k)] = DL_DEFAULT_KIT[s][k];
  par[TP_R] = 64;                                // kit length scale 1x; lag, attack and random off
  // LOOM-8's default kit keeps its sends: the second one (a little room on the clap and fm keys) is our reverb send,
  // the first (none) our delay send. See kKeyParamDp.
}

SD_CODE AudioSynthDrums::Impl& AudioSynthDrums::impl() { return *reinterpret_cast<Impl*>(implStorage_); }
SD_CODE const AudioSynthDrums::Impl& AudioSynthDrums::impl() const { return *reinterpret_cast<const Impl*>(implStorage_); }

SD_CODE AudioSynthDrums::AudioSynthDrums() : AudioStream(0, nullptr) {
  static_assert(sizeof(Impl) <= kImplBytes, "kImplBytes is too small for Impl");
  static_assert(kKeys == DL_NSOUND, "the engine's key count");
  Impl* p = new (implStorage_) Impl();
  p->head = p->tail = 0;
  p->loadDefaultKit();
  for (uint8_t k = 0; k < kKeys; k++) notes_[k] = defaultNote(k);
  drumline_init(p->dl(), p->par);
}

SD_CODE void AudioSynthDrums::update() {
  const uint32_t t0 = ARM_DWT_CYCCNT;
  Impl& m = impl();
  m.drain();
#ifdef SYNTH_DRUMS_DEBUG
  const bool one_voice = drumline_voices(m.dl()) == 1;
#endif
  if (drumline_sounding(m.dl())) {
    audio_block_t* left = allocate();
    audio_block_t* right = allocate();
    audio_block_t* reverbSend = allocate();
    audio_block_t* delay1Send = allocate();
    audio_block_t* delay2Send = allocate();
    if (left && right && reverbSend && delay1Send && delay2Send) {
      memset(m.l, 0, sizeof m.l);
      memset(m.r, 0, sizeof m.r);
      memset(m.s1, 0, sizeof m.s1);
      memset(m.s2, 0, sizeof m.s2);
      memset(m.s3, 0, sizeof m.s3);
      drumline_render(m.dl(), m.l, m.r, m.s1, m.s2, m.s3, AUDIO_BLOCK_SAMPLES);
      for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        left->data[i] = toS16(m.l[i]);
        right->data[i] = toS16(m.r[i]);
        reverbSend->data[i] = toS16(m.s2[i]);
        delay1Send->data[i] = toS16(m.s1[i]);
        delay2Send->data[i] = toS16(m.s3[i]);
      }
      transmit(left, 0);
      transmit(right, 1);
      transmit(reverbSend, 2);
      transmit(delay1Send, 3);
      transmit(delay2Send, 4);
    }
    if (left) release(left);
    if (right) release(right);
    if (reverbSend) release(reverbSend);
    if (delay1Send) release(delay1Send);
    if (delay2Send) release(delay2Send);
  }
  const uint32_t cycles = ARM_DWT_CYCCNT - t0;
  lastCycles_ = cycles;
  if (cycles > maxCycles_) maxCycles_ = cycles;
#ifdef SYNTH_DRUMS_DEBUG
  if (one_voice) {
    const uint8_t mo = model(dbg_last_key);
    dbg_n[mo]++;
    dbg_sum[mo] += cycles;
    if (cycles > dbg_max[mo]) dbg_max[mo] = cycles;
  }
#endif
}

SD_CODE void AudioSynthDrums::noteOn(uint8_t key, uint8_t velocity, int8_t semitones) {
  if (key >= kKeys || velocity == 0) return;
  hits_[key] = hits_[key] + 1;                  // (for the activity lights on the page)
  impl().push({CMD_HIT, key, velocity > 127 ? (uint8_t)127 : velocity, semitones});
}

SD_CODE void AudioSynthDrums::noteOff(uint8_t key) {
  if (key >= kKeys) return;
  impl().push({CMD_RELEASE, key, 0, 0});
}

SD_CODE void AudioSynthDrums::choke() { impl().push({CMD_CHOKE, 0, 0, 0}); }

SD_CODE void AudioSynthDrums::setModel(uint8_t key, uint8_t model) {
  if (key >= kKeys || model >= kModels) return;
  impl().loadModelDefaults(key, kModelId[model]);
  if (kModelId[model] == DM_SAMPLE) impl().par[TP_DRUM(key, DP_K1)] = 53;   // a drum sample to start from: "Kick 808"
}

SD_CODE void AudioSynthDrums::setKnob(uint8_t key, uint8_t knob, uint8_t value) {
  if (key >= kKeys || knob >= kKnobs) return;
  Impl& m = impl();
  m.par[knob < 4 ? TP_DRUM(key, DP_K1 + knob) : TP_DRUMX(key, knob - 4)] = value > 127 ? 127 : value;
}

SD_CODE void AudioSynthDrums::setKeyParam(uint8_t key, KeyParam param, uint8_t value) {
  if (key >= kKeys || param >= kKeyParams) return;
  impl().par[TP_DRUM(key, kKeyParamDp[param])] = value > 127 ? 127 : value;
}

SD_CODE void AudioSynthDrums::setSampleName(uint8_t key, const char* name) {
  if (key >= kKeys) return;
  strlcpy(sampleName_[key], name ? name : "", sizeof sampleName_[key]);
}

SD_CODE void AudioSynthDrums::loadDefaultKit() {
  impl().loadDefaultKit();
  memset(sampleName_, 0, sizeof sampleName_);
  for (uint8_t k = 0; k < kKeys; k++) notes_[k] = defaultNote(k);
}

SD_CODE void AudioSynthDrums::setNote(uint8_t key, uint8_t note) {
  if (key < kKeys) notes_[key] = note > 127 ? 127 : note;
}

SD_CODE uint8_t AudioSynthDrums::defaultNote(uint8_t key) {
  // General MIDI drums: kick, snare, closed hat, open hat, clap, low tom, high tom, conga, maracas, wood block, cowbell
  static const uint8_t kNotes[kKeys] = { 36, 38, 42, 46, 39, 45, 50, 64, 70, 76, 56 };
  return key < kKeys ? kNotes[key] : 0;
}

SD_CODE uint8_t AudioSynthDrums::model(uint8_t key) const {
  if (key >= kKeys) return 0;
  const uint8_t id = impl().par[TP_DRUM(key, DP_MODEL)];
  for (uint8_t i = 0; i < kModels; i++)
    if (kModelId[i] == id) return i;
  return 0;
}

SD_CODE uint8_t AudioSynthDrums::knob(uint8_t key, uint8_t knob) const {
  if (key >= kKeys || knob >= kKnobs) return 0;
  return impl().par[knob < 4 ? TP_DRUM(key, DP_K1 + knob) : TP_DRUMX(key, knob - 4)];
}

SD_CODE uint8_t AudioSynthDrums::keyParam(uint8_t key, KeyParam param) const {
  if (key >= kKeys || param >= kKeyParams) return 0;
  return impl().par[TP_DRUM(key, kKeyParamDp[param])];
}

SD_CODE uint8_t AudioSynthDrums::lastHit(uint8_t key) const { return key < kKeys ? drumline_hitv[key] : 0; }

SD_CODE const char* AudioSynthDrums::modelName(uint8_t model) {
  return model < kModels ? DM_NAME[kModelId[model]] : "";
}

SD_CODE uint8_t AudioSynthDrums::knobCount(uint8_t model) {
  return model < kModels ? DM_NKNOB[kModelId[model]] : 0;
}

SD_CODE const char* AudioSynthDrums::knobName(uint8_t model, uint8_t knob) {
  if (model >= kModels || knob >= kKnobs) return "";
  const uint8_t id = kModelId[model];
  const char* n = knob < 4 ? DM_KNOB[id][knob] : DM_KNOB2[id][knob - 4];
  return n ? n : "";
}

SD_CODE const char* AudioSynthDrums::keyName(uint8_t key) { return key < kKeys ? DL_SOUND_NAME[key] : ""; }
