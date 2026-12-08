// SPDX-License-Identifier: GPL-3.0-only
// See synth_drums.h. The drum engine itself is LOOM-8's (loom_drumline.c, see NOTICE.md).
//
// RAM1 (Teensy 4): every function here runs from flash (SD_CODE), every constant table is in flash (SD_DATA), the
// state is in PSRAM (SD_EXT) and the render buffers are on the stack of update() (1.3 KB, only while it runs).
#include "synth_drums.h"
#include "sd_flash.h"
#include "config.h"
#include "drums.h"
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];   // MicroDexed-touch's drum table (drumset.h)
#include <new>

// Threads. On the Teensy, update() runs in the audio interrupt and everything else in the main loop or other
// interrupts, on one core. Elsewhere (the Linux / Circle builds) update() runs on an audio thread, MIDI and the UI on
// others, possibly on other cores: the values handed between them are read and written with acquire / release
// ordering (GCC's __atomic builtins, which are plain loads and stores with barriers on the Teensy too).
#define SD_LOAD(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define SD_STORE(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)
// update()'s cost in CPU cycles: the Teensy's cycle counter; elsewhere none (the stats stay 0)
#if defined(ARM_DWT_CYCCNT)
#define SD_CYCLES() ((uint32_t)ARM_DWT_CYCCNT)
#else
#define SD_CYCLES() 0u
#endif

extern "C" {
#include "loom_drumline.h"   // also pulls in loom_synth_shim.h (parameter layout, sample and 909 stand-ins)
}

namespace {

// The models offered, in the order of AudioSynthDrums' model index (saved kits store that index: new models go
// last).
SD_DATA const uint8_t kModelId[AudioSynthDrums::kModels] = {
  DM_KICK, DM_SNARE, DM_HIHAT, DM_CLAP, DM_SHAKER, DM_TAMB, DM_RESO, DM_CONGA, DM_TOM, DM_FM,
  DM_XKICK, DM_XSNARE, DM_XHAT, DM_XCLAP, DM_XTOM, DM_XRIM, DM_XFM, DM_XNOISE,
  DM_CLANG, DM_SOPHIE,
  DM_909KICK, DM_909SNARE, DM_909TOM, DM_909RIM, DM_909CLAP,
  DM_SAMPLE,
  DM_909CH, DM_909OH, DM_909RIDE, DM_909CRASH                   // (new models go last: kits are saved by number)
};

// engine parameter (DP_*) for each KeyParam
SD_DATA const uint8_t kKeyParamDp[AudioSynthDrums::kKeyParams] = {
  DP_RANDOM, DP_PAN, DP_VOLUME, DP_MODE, DP_ATTACK, DP_HOLD, DP_DECAY, DP_LAG,
  DP_CUT, DP_RES, DP_FENV, DP_DRIVE, DP_FTYPE,
  DP_SEND2,   // P_SEND_REVERB: LOOM-8's default kit puts "a little room" on its second send
  DP_SEND1,   // P_SEND_DELAY1
  DP_SEND3    // P_SEND_DELAY2
};

// General MIDI drums: kick, snare, closed hat, open hat, clap, low tom, high tom, conga, maracas, wood block, cowbell
SD_DATA const uint8_t kDefaultNotes[AudioSynthDrums::kKeys] = { 36, 38, 42, 46, 39, 45, 50, 64, 70, 76, 56 };

enum CmdType : uint8_t { CMD_HIT, CMD_RELEASE, CMD_CHOKE };
struct Cmd { uint8_t type, key, velocity; int8_t semitones; };
constexpr uint8_t kQueueSize = 32;   // power of two
constexpr int kPvStep = 32;                      // preview: a min / max pair per 32 samples (0.7 ms)
constexpr int kPvMax = 2752;                     // up to 2 s
constexpr int kChunk = SY_CHUNK;                 // update() renders a block in control chunks (64 samples: the engine
                                                 // re-reads the knobs per chunk, whatever the block size)
static_assert(AUDIO_BLOCK_SAMPLES % kChunk == 0, "an audio block is a whole number of control chunks");
constexpr int kPvChunks = 4;                     // chunks of preview rendered per update() (256 samples)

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
  *rate = SAMPLE_RATE;                              // the drum table plays at the engine's rate (sample_rate.h)
  *channels = ch;
  return 1;
}

// Is the PSRAM there (sd_flash.h)? external_psram_size: the Teensy core's (startup.c), MB found at boot. Declared as
// UI.cpp declares it (C++; a global variable's name is the same either way, so both reach the core's).
#if SD_EXT_IN_PSRAM
extern uint8_t external_psram_size;
extern "C" SD_CODE int sd_psram_ok(void) { return external_psram_size > 0; }
#else
extern "C" SD_CODE int sd_psram_ok(void) { return 1; }
#endif

// Everything the engine needs, in one block (in PSRAM). No member has a default initialiser that matters: the block is
// constructed with placement new, which zeroes it, before anything reads it.
struct AudioSynthDrums::Impl {
  uint8_t par[NTP];                                          // the kit's parameter bytes
  alignas(8) uint8_t engine[DRUMLINE_BYTES];                 // the engine's voices and filter state
  Cmd queue[kQueueSize];
  volatile uint8_t ready[kQueueSize];        // a slot's command is complete (push() sets it, drain() clears it)
  volatile uint8_t head, tail;               // free-running 0..255: the next slot to claim, the next to read
  char sampleName[kKeys][kSampleNameLen + 1];                // the sample each key's kit was made with

  // the waveform preview: its own engine and copy of the kit, rendered by update() (see requestPreview)
  uint8_t pvPar[NTP];
  alignas(8) uint8_t pvEngine[DRUMLINE_BYTES];
  int16_t pvMin[kPvMax], pvMax[kPvMax];      // mono (L + R) x 8192, a pair per kPvStep samples
  volatile uint16_t pvN;                     // pairs made
  volatile uint8_t pvReq;                    // key + 1 asked for (main loop), 0 = none
  volatile uint8_t pvRun;                    // update() is rendering one
  volatile uint32_t pvVersion;               // +1 when one is finished

  drumline_t* dl();
  drumline_t* pv() { return reinterpret_cast<drumline_t*>(pvEngine); }
  void previewStep();
  void push(const Cmd& c);
  void drain();
  void loadModelDefaults(uint8_t key, uint8_t id);
  void loadDefaultKit();
};

// Its storage. PSRAM is not cleared at boot: raw bytes, no initialiser, constructed by AudioSynthDrums' constructor.
alignas(32) static uint8_t sd_impl_mem[sizeof(AudioSynthDrums::Impl)] SD_EXT;

SD_CODE drumline_t* AudioSynthDrums::Impl::dl() { return reinterpret_cast<drumline_t*>(engine); }

// The note queue: any number of writers (main loop, MIDI, timer interrupts; on other platforms threads and other
// cores), one reader (update()). Lock-free, so it is safe from an interrupt that lands in the middle of another
// push() and never disables interrupts: a writer claims a slot by advancing head with compare-and-swap, writes the
// command, then marks the slot ready. The reader takes slots in order and stops at the first one not ready yet (a
// writer that was interrupted between claiming and marking): it is taken by the next update().
SD_CODE void AudioSynthDrums::Impl::push(const Cmd& c) {
  uint8_t h = SD_LOAD(head);
  for (;;) {
    if ((uint8_t)(h - SD_LOAD(tail)) >= kQueueSize) return;   // full: the newest command is dropped
    if (__atomic_compare_exchange_n(&head, &h, (uint8_t)(h + 1), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) break;
  }                                           // (a failed swap reloads h: another writer was first)
  const uint8_t s = h & (kQueueSize - 1);
  queue[s] = c;
  SD_STORE(ready[s], (uint8_t)1);             // (after the command: the reader sees it whole)
}

SD_CODE void AudioSynthDrums::Impl::drain() {
  for (;;) {
    const uint8_t t = tail, s = t & (kQueueSize - 1);
    if (!SD_LOAD(ready[s])) break;            // empty, or the next writer has not finished
    const Cmd c = queue[s];
    ready[s] = 0;
    SD_STORE(tail, (uint8_t)(t + 1));         // (after clearing: a writer that sees the slot free sees it unmarked)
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

SD_CODE void AudioSynthDrums::Impl::loadModelDefaults(uint8_t key, uint8_t id) {
  par[TP_DRUM(key, DP_MODEL)] = id;
  for (uint8_t k = 0; k < 4; k++) {
    par[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[id][k];
    par[TP_DRUMX(key, k)] = DM_DEFAULT2[id][k];
  }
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

// In update(): start a requested preview, then render a little more of the running one.
SD_CODE void AudioSynthDrums::Impl::previewStep() {
  const uint8_t req = __atomic_exchange_n(&pvReq, (uint8_t)0, __ATOMIC_ACQUIRE);   // (taken and cleared at once)
  if (req) {                                     // (a new request replaces one that is running)
    const uint8_t key = req - 1;
    memcpy(pvPar, par, sizeof pvPar);            // the kit as it is now
    pvPar[TP_A] = 0;                             // no kit lag or fade-in: the hit starts at once
    pvPar[TP_D] = 0;
    pvPar[TP_DRUM(key, DP_LAG)] = 0;
    pvPar[TP_DRUM(key, DP_MODE)] = PM_ONESHOT;   // gated and loop keys: one hit, to its end
    drumline_init(pv(), pvPar);                  // (frees the preview's slots)
    drumline_set_preview(pv());
    drumline_hit(pv(), key, 100, 0, 0, 0);
    pvN = 0;
    SD_STORE(pvRun, (uint8_t)1);
  }
  if (!pvRun) return;
  float l[kChunk], r[kChunk], s1[kChunk], s2[kChunk], s3[kChunk];
  for (int b = 0; b < kPvChunks && pvRun; b++) {               // 64 samples at a time
    memset(l, 0, sizeof l);
    memset(r, 0, sizeof r);
    memset(s1, 0, sizeof s1);
    memset(s2, 0, sizeof s2);
    memset(s3, 0, sizeof s3);
    drumline_render(pv(), l, r, s1, s2, s3, kChunk);
    uint16_t n = pvN;
    for (int j = 0; j < kChunk && n < kPvMax; j += kPvStep, n++) {
      float mn = l[j] + r[j], mx = mn;
      for (int i = j + 1; i < j + kPvStep; i++) {
        const float x = l[i] + r[i];
        if (x < mn) mn = x;
        if (x > mx) mx = x;
      }
      mn *= 8192.0f;
      mx *= 8192.0f;
      pvMin[n] = (int16_t)(mn < -32767.0f ? -32767.0f : mn > 32767.0f ? 32767.0f : mn);
      pvMax[n] = (int16_t)(mx < -32767.0f ? -32767.0f : mx > 32767.0f ? 32767.0f : mx);
    }
    pvN = n;
    if (n >= kPvMax || !drumline_sounding(pv())) {   // its end, or 2 s
      SD_STORE(pvRun, (uint8_t)0);
      SD_STORE(pvVersion, pvVersion + 1);        // (after the data: a reader that sees it sees the data)
    }
  }
}

SD_CODE AudioSynthDrums::AudioSynthDrums() : AudioStream(0, nullptr) {
  static_assert(kKeys == DL_NSOUND, "the engine's key count");
  for (uint8_t k = 0; k < kKeys; k++) notes_[k] = defaultNote(k);
  if (!sd_psram_ok()) return;                    // no PSRAM chip: impl_ stays null, the drums stay silent
  Impl* p = new (sd_impl_mem) Impl();            // value-initialised: all zero
  p->head = p->tail = 0;
  p->loadDefaultKit();
  drumline_init(p->dl(), p->par);
  impl_ = p;                                     // last: update() may run from now on
}

SD_CODE void AudioSynthDrums::update() {
  Impl* m = impl_;
  if (!m) return;
  const uint32_t t0 = SD_CYCLES();
  m->drain();
  m->previewStep();
#ifdef SYNTH_DRUMS_DEBUG
  const bool one_voice = drumline_voices(m->dl()) == 1;
#endif
  if (drumline_sounding(m->dl())) {
    audio_block_t* left = allocate();
    audio_block_t* right = allocate();
    audio_block_t* reverbSend = allocate();
    audio_block_t* delay1Send = allocate();
    audio_block_t* delay2Send = allocate();
    if (left && right && reverbSend && delay1Send && delay2Send) {
      // A control chunk at a time (two per 128-sample block, one per 64-sample block). The buffers are on the
      // stack: they cost RAM1 only while update() runs.
      float l[kChunk], r[kChunk], s1[kChunk], s2[kChunk], s3[kChunk];   // s2 -> reverb, s1 -> delay 1, s3 -> delay 2
      for (int h = 0; h < AUDIO_BLOCK_SAMPLES; h += kChunk) {
        memset(l, 0, sizeof l);
        memset(r, 0, sizeof r);
        memset(s1, 0, sizeof s1);
        memset(s2, 0, sizeof s2);
        memset(s3, 0, sizeof s3);
        drumline_render(m->dl(), l, r, s1, s2, s3, kChunk);
        for (int i = 0; i < kChunk; i++) {
          left->data[h + i] = toS16(l[i]);
          right->data[h + i] = toS16(r[i]);
          reverbSend->data[h + i] = toS16(s2[i]);
          delay1Send->data[h + i] = toS16(s1[i]);
          delay2Send->data[h + i] = toS16(s3[i]);
        }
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
  const uint32_t cycles = SD_CYCLES() - t0;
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
  if (!impl_ || key >= kKeys || velocity == 0) return;
  hits_[key] = hits_[key] + 1;                  // (for the activity lights on the page)
  impl_->push({CMD_HIT, key, velocity > 127 ? (uint8_t)127 : velocity, semitones});
}

SD_CODE void AudioSynthDrums::noteOff(uint8_t key) {
  if (!impl_ || key >= kKeys) return;
  impl_->push({CMD_RELEASE, key, 0, 0});
}

SD_CODE void AudioSynthDrums::choke() {
  if (impl_) impl_->push({CMD_CHOKE, 0, 0, 0});
}

SD_CODE void AudioSynthDrums::setModel(uint8_t key, uint8_t model) {
  if (!impl_ || key >= kKeys || model >= kModels) return;
  impl_->loadModelDefaults(key, kModelId[model]);
  if (kModelId[model] == DM_SAMPLE) impl_->par[TP_DRUM(key, DP_K1)] = 53;   // a drum sample to start from: "Kick 808"
}

SD_CODE void AudioSynthDrums::setKnob(uint8_t key, uint8_t knob, uint8_t value) {
  if (!impl_ || key >= kKeys || knob >= kKnobs) return;
  impl_->par[knob < 4 ? TP_DRUM(key, DP_K1 + knob) : TP_DRUMX(key, knob - 4)] = value > 127 ? 127 : value;
}

SD_CODE void AudioSynthDrums::setKeyParam(uint8_t key, KeyParam param, uint8_t value) {
  if (!impl_ || key >= kKeys || param >= kKeyParams) return;
  if (param == P_LAG) value = 0;                 // lag retired: kept in the saved format, always 0
  impl_->par[TP_DRUM(key, kKeyParamDp[param])] = value > 127 ? 127 : value;
}

SD_CODE const char* AudioSynthDrums::sampleName(uint8_t key) const {
  return impl_ && key < kKeys ? impl_->sampleName[key] : "";
}

SD_CODE void AudioSynthDrums::setSampleName(uint8_t key, const char* name) {
  if (!impl_ || key >= kKeys) return;
  strlcpy(impl_->sampleName[key], name ? name : "", sizeof impl_->sampleName[key]);
}

SD_CODE void AudioSynthDrums::loadDefaultKit() {
  for (uint8_t k = 0; k < kKeys; k++) notes_[k] = defaultNote(k);
  if (!impl_) return;
  impl_->loadDefaultKit();
  memset(impl_->sampleName, 0, sizeof impl_->sampleName);
}

SD_CODE void AudioSynthDrums::setNote(uint8_t key, uint8_t note) {
  if (key < kKeys) notes_[key] = note > 127 ? 127 : note;
}

SD_CODE uint8_t AudioSynthDrums::defaultNote(uint8_t key) {
  return key < kKeys ? kDefaultNotes[key] : 0;
}

SD_CODE uint8_t AudioSynthDrums::model(uint8_t key) const {
  if (!impl_ || key >= kKeys) return 0;
  const uint8_t id = impl_->par[TP_DRUM(key, DP_MODEL)];
  for (uint8_t i = 0; i < kModels; i++)
    if (kModelId[i] == id) return i;
  return 0;
}

SD_CODE uint8_t AudioSynthDrums::knob(uint8_t key, uint8_t knob) const {
  if (!impl_ || key >= kKeys || knob >= kKnobs) return 0;
  return impl_->par[knob < 4 ? TP_DRUM(key, DP_K1 + knob) : TP_DRUMX(key, knob - 4)];
}

SD_CODE uint8_t AudioSynthDrums::keyParam(uint8_t key, KeyParam param) const {
  if (!impl_ || key >= kKeys || param >= kKeyParams) return 0;
  return impl_->par[TP_DRUM(key, kKeyParamDp[param])];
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
  return knob < 4 ? DM_KNOB[id][knob] : DM_KNOB2[id][knob - 4];   // ("" for an unused knob)
}

// ---- how a knob is shown (see synth_drums.h) ----

namespace {
// The choices are char arrays in flash (a literal would sit in RAM1).
SD_DATA const char kOffOn[2][4] = {"off", "on"};

struct KnobInfo {
  AudioSynthDrums::KnobKind kind;
  uint8_t steps;
  const char* names;     // steps names of `stride` bytes each (flash), or null
  uint8_t stride;
};

SD_CODE KnobInfo knobInfo(uint8_t model, uint8_t knob) {
  using D = AudioSynthDrums;
  const KnobInfo bar = {D::KK_BAR, 0, nullptr, 0};
  const KnobInfo shape = {D::KK_LIST, 7, &DM9_SHAPE_N[0][0], sizeof DM9_SHAPE_N[0]};
  if (model >= D::kModels) return bar;
  switch (kModelId[model]) {
    case DM_SAMPLE:
      if (knob == 1) return {D::KK_SEMI, 0, nullptr, 0};
      if (knob == 2) return {D::KK_PERCENT, 0, nullptr, 0};
      if (knob == 3) return {D::KK_TOGGLE, 2, &kOffOn[0][0], sizeof kOffOn[0]};
      return bar;
    case DM_SOPHIE:
      if (knob == 4) return {D::KK_LIST, 7, &SPH_MODEL_N[0][0], sizeof SPH_MODEL_N[0]};
      if (knob == 6) return {D::KK_SIGNED, 0, nullptr, 0};
      return bar;
    case DM_CLANG:
      if (knob == 4) return {D::KK_LIST, 4, &CLANG_MODEL_N[0][0], sizeof CLANG_MODEL_N[0]};
      if (knob == 5) return {D::KK_SIGNED, 0, nullptr, 0};
      return bar;
    // the 909 models (loom_drumline.c, the LIST bit mask in render: which knob is a list)
    case DM_909KICK: return knob == 6 ? shape : bar;
    case DM_909SNARE: return knob == 5 ? shape : bar;
    case DM_909TOM:
      if (knob == 3) return {D::KK_LIST, 3, &DM9_SIZE_N[0][0], sizeof DM9_SIZE_N[0]};
      return knob == 5 ? shape : bar;
    case DM_909RIM: return knob == 2 ? shape : bar;
    case DM_909CLAP:
    case DM_909CH:
    case DM_909OH:
    case DM_909RIDE:
    case DM_909CRASH: return knob == 3 ? shape : bar;
    default: return bar;
  }
}
}  // namespace

SD_CODE AudioSynthDrums::KnobKind AudioSynthDrums::knobKind(uint8_t model, uint8_t knob) { return knobInfo(model, knob).kind; }

SD_CODE uint8_t AudioSynthDrums::knobSteps(uint8_t model, uint8_t knob) { return knobInfo(model, knob).steps; }

SD_CODE uint8_t AudioSynthDrums::knobIndex(uint8_t model, uint8_t knob, uint8_t value) {
  const KnobInfo ki = knobInfo(model, knob);
  if (ki.kind == KK_TOGGLE) return value & 1u;                   // the engine: an odd number is on
  if (ki.kind != KK_LIST) return 0;
  const uint8_t id = model < kModels ? kModelId[model] : 0;
  if (id == DM_SOPHIE) return value % ki.steps;                  // sophie: value % 7
  if (id == DM_CLANG) return value & 3u;                         // clang: value & 3
  return value < ki.steps ? value : ki.steps - 1;                // the 909 lists: capped at the last choice
}

SD_CODE uint8_t AudioSynthDrums::knobValue(uint8_t model, uint8_t knob, uint8_t index) {
  const KnobInfo ki = knobInfo(model, knob);
  if (ki.kind == KK_TOGGLE) return index ? 127 : 0;
  if (ki.kind != KK_LIST) return index;
  return index < ki.steps ? index : ki.steps - 1;
}

SD_CODE const char* AudioSynthDrums::knobChoice(uint8_t model, uint8_t knob, uint8_t index) {
  const KnobInfo ki = knobInfo(model, knob);
  if ((ki.kind != KK_LIST && ki.kind != KK_TOGGLE) || index >= ki.steps) return "";
  return ki.names + (uint16_t)index * ki.stride;
}

SD_CODE int16_t AudioSynthDrums::knobShown(uint8_t model, uint8_t knob, uint8_t value) {
  switch (knobInfo(model, knob).kind) {
    case KK_SIGNED: return (int16_t)value - 64;
    case KK_SEMI: { const int16_t st = (int16_t)value - 64; return st < -24 ? -24 : st > 24 ? 24 : st; }   // the engine clamps to +-24
    case KK_PERCENT: { const int16_t p = (int16_t)(value * 100 / 127); return p > 99 ? 99 : p; }          // the engine: at most 0.99 of the sample
    default: return value;
  }
}

SD_CODE const char* AudioSynthDrums::keyName(uint8_t key) { return key < kKeys ? DL_SOUND_NAME[key] : ""; }

SD_CODE void AudioSynthDrums::requestPreview(uint8_t key) {
  if (impl_ && key < kKeys) SD_STORE(impl_->pvReq, (uint8_t)(key + 1));
}

SD_CODE uint32_t AudioSynthDrums::previewVersion() const { return impl_ ? SD_LOAD(impl_->pvVersion) : 0; }

SD_CODE bool AudioSynthDrums::previewColumns(uint8_t w, int8_t* hi, int8_t* lo) const {
  const Impl* m = impl_;
  if (!m || !w) return false;
  const uint32_t ver = SD_LOAD(m->pvVersion);
  if (ver == 0 || SD_LOAD(m->pvRun) || SD_LOAD(m->pvReq)) return false;
  const int n = m->pvN;
  int peak = 0;                                  // the largest value
  for (int i = 0; i < n; i++) {
    const int a = m->pvMax[i] > -m->pvMin[i] ? m->pvMax[i] : -m->pvMin[i];
    if (a > peak) peak = a;
  }
  // Trim the quiet end: everything after the last moment the sound still swings by more than 1/16 of its full swing
  // (-24 dB). The swing (max - min) is measured over 29 ms, longer than a cycle of the lowest kick (so a slow, loud
  // wave counts as loud), and an offset (a filter settling) does not count as sound.
  constexpr int kWin = 40;                       // pairs: 40 x 32 samples = 29 ms
  int len = n;
  while (len > 0) {
    int hi = -32768, lo = 32767;
    for (int i = len - 1; i >= 0 && i > len - 1 - kWin; i--) {
      if (m->pvMax[i] > hi) hi = m->pvMax[i];
      if (m->pvMin[i] < lo) lo = m->pvMin[i];
    }
    if ((hi - lo) * 16 > 2 * peak) break;
    len--;
  }
  if (len < 8) len = n < 8 ? n : 8;
  for (int c = 0; c < w; c++) {
    int a = c * len / w, b = (c + 1) * len / w;
    if (b <= a) b = a + 1;
    int mx = 0, mn = 0;
    for (int i = a; i < b && i < n; i++) {
      if (m->pvMax[i] > mx) mx = m->pvMax[i];
      if (m->pvMin[i] < mn) mn = m->pvMin[i];
    }
    hi[c] = peak ? (int8_t)(mx * 127 / peak) : 0;
    lo[c] = peak ? (int8_t)(mn * 127 / peak) : 0;
  }
  // a new preview started while this one was read (the audio side runs on): it was overwritten, try again later
  return SD_LOAD(m->pvVersion) == ver && !SD_LOAD(m->pvRun) && !SD_LOAD(m->pvReq);
}

SD_CODE float AudioSynthDrums::keySeconds(uint8_t value) { return drumline_key_secs(value); }
SD_CODE float AudioSynthDrums::cutoffHz(uint8_t value) { return drumline_cutoff_hz(value); }
