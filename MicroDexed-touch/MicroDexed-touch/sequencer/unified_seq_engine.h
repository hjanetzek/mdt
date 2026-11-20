// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_engine.h : playback engine
//
//  Hardware independent. Sound goes out through a UseqOutput (implemented
//  for the firmware in unified_seq_output.cpp, mocked in the host tests),
//  the clock comes from unified_seq_transport.cpp.
//
//  Contexts
//    tick()            timer callback, 96 PPQN
//    everything else   main loop
//
//  Timing model
//    All tracks share one 16th grid (24 ticks per step). Each track has its
//    own step counter and pattern length, so patterns of different length
//    run side by side (polyrhythm).
//    A song row lasts as long as its longest chain (sum of pattern lengths x
//    repeats); shorter chains loop until the row ends. All tracks move to
//    the next row together.
//
//    Tape tracks (UseqTrack::mode == USEQ_TRACK_TAPE) ignore the song grid.
//    They play their tape at the absolute song step (songStep()), so they
//    follow loops and start positions. With an empty song grid the engine
//    plays the tapes alone, looping over the longest one.
//
//  Voice / bank / pool FX load from SD card and must not run in the timer.
//  The engine looks one step ahead (half a step early) and queues them;
//  service() executes the queue in the main loop.
// ============================================================================
#pragma once
#include "sequencer/unified_seq_store.h"


// ---------------------------------------------------------------------------
//  Output interface
//  'dest' is an instrument code (see UseqInsCode in unified_seq_types.h).
// ---------------------------------------------------------------------------
class UseqOutput {
public:
  virtual ~UseqOutput() {}
  // timer context
  virtual void noteOn(uint8_t dest, uint8_t note, uint8_t vel) = 0;
  virtual void noteOff(uint8_t dest, uint8_t note) = 0;
  virtual void pitchedDrum(uint8_t sample, uint8_t note, uint8_t vel) = 0;
  virtual void controlChange(uint8_t dest, uint8_t cc, uint8_t val) = 0;
  virtual void pitchBend(uint8_t dest, int16_t bend) = 0;
  virtual void channelPressure(uint8_t dest, uint8_t val) = 0;
  virtual void polyPressure(uint8_t dest, uint8_t note, uint8_t val) = 0;
  virtual void audioFx(uint8_t dest, uint8_t cmd, uint8_t val) = 0;   // REV DLY CHR PAN VOL
  virtual void midiRealtime(uint8_t type) = 0;                        // USEQ_RT_*
  // main loop context
  virtual void voiceFx(uint8_t dest, uint8_t cmd, uint8_t val) = 0;   // V+ V- VS BS PS VC
  virtual void resetVoiceFx() = 0;                                    // song start
};

enum UseqRealtime : uint8_t { USEQ_RT_CLOCK = 0, USEQ_RT_START, USEQ_RT_STOP, USEQ_RT_CONTINUE };

enum UseqPlayMode : uint8_t {
  USEQ_PLAY_SONG = 0,      // song rows, loop markers
  USEQ_PLAY_PATTERN = 1    // one pattern looped on one track (editing)
};

enum UseqClockMode : uint8_t {
  USEQ_CLOCK_INTERNAL = 0, USEQ_CLOCK_MASTER = 1, USEQ_CLOCK_SLAVE = 2
};

// Destination code helpers
static constexpr uint8_t USEQ_DEST_USB_BASE = 16;
static constexpr uint8_t USEQ_DEST_DIN_BASE = 32;
static constexpr uint8_t USEQ_DEST_INT_BASE = 48;
static constexpr uint8_t USEQ_DEST_CV = 64;
uint8_t useq_track_dest(const UseqTrack& t);
// destination of a device / instrument / channel setting (as a track's)
uint8_t useq_dest_of(uint8_t device, uint8_t instrument, uint8_t channel);

// ---------------------------------------------------------------------------
//  TAPE1-4: four linear tracks of their own, beside the 12 SONG and the 12
//  LIVE tracks. Each has its own instrument (device / instrument / channel)
//  and its own tape (512 bars). No SONG or LIVE track is used for them.
//
//  Storage: the store keeps tapes per track index, and the 12 SONG tracks
//  never use theirs (they play chains), so TAPE n keeps its notes in the
//  tape of index useq_tape_store(n) = n. Only the TAPE code reads them; the
//  SONG tracks 1-4 themselves are not affected.
//
//  Song recordings of older projects (and imports of the old Live
//  Sequencer) are in the tapes of the LIVE tracks (layer = TAPE1-4); they
//  keep playing with their LIVE track's instrument, under the TAPE's mute.
// ---------------------------------------------------------------------------
struct UseqTapeCfg {
  uint8_t device;       // as UseqTrack
  uint8_t instrument;
  uint8_t channel;
  uint8_t quantize;     // REC QUANTIZE (UseqQuantize), 0 = off
};
extern UseqTapeCfg useqTapeCfg[USEQ_NUM_LAYERS];
inline uint8_t useq_tape_store(uint8_t tape) { return (uint8_t)(tape & 3); }   // tape index in the store
// TAPE1-4: DX1-DX4, internal
void useq_tape_cfg_reset();
// the instrument TAPE n plays with
uint8_t useq_tape_dest(uint8_t tape);
// voices of the TAPEs are kept apart from every track (track id USEQ_TAPE_VOICE + n)
static constexpr uint8_t USEQ_TAPE_VOICE = 0xF0;
inline bool useq_dest_is_drum(uint8_t d) { return d == USEQ_INS_DRUM || d == USEQ_INS_SLICES; }
// a kit: the note picks the sound (drum samples, slices, Synth Drums keys), so
// no transpose may move it. (The Synth Drums are not "drum" above: their
// GATED / LOOP keys need their note-offs.)
inline bool useq_dest_is_kit(uint8_t d) { return useq_dest_is_drum(d) || d == USEQ_INS_SYNTHDRUMS; }
inline bool useq_dest_is_dexed(uint8_t d) {
  return d == USEQ_INS_DX1 || d == USEQ_INS_DX2 || d == USEQ_INS_DX3 || d == USEQ_INS_DX4;
}

// Chord intervals (semitones), used by the engine and the editors
extern const int8_t useq_chord_intervals[USEQ_CHORD_COUNT][8];
extern const char   useq_chord_names[USEQ_CHORD_COUNT][6];

// Live position of one track, for the UI and the recorder
struct UseqTrackPos {
  uint8_t chain;     // USEQ_NONE = idle
  uint8_t slot;
  uint8_t pattern;
  uint8_t step;
};

class UseqEngine {
public:
  static constexpr uint8_t  VOICE_COUNT = USEQ_MAX_VOICES;   // polyphony, unified_seq_config.h
  static_assert(USEQ_MAX_VOICES >= 4 && USEQ_MAX_VOICES <= 254, "USEQ_MAX_VOICES: 4..254");
  static constexpr uint8_t  ARP_MAX_HELD = 16;
  static constexpr uint8_t  ARP_MAX_SEQ = 64;
  static constexpr uint8_t  VOICE_FX_QUEUE = 32;
  static constexpr uint32_t OFF_NEVER = 0xFFFFFFFFUL;

  void begin(UseqStore* store, UseqOutput* out);

  // ---- transport (main loop) --------------------------------------------
  bool start(uint8_t fromRow = 0, uint8_t countInBars = 0);   // song mode
  bool startPattern(uint8_t track, uint8_t pattern); // pattern mode
  void stop();
  bool isRunning() const { return running_; }
  bool inCountIn() const { return countIn_ > 0; }

  // ---- metronome ----------------------------------------------------------
  enum MetroMode : uint8_t { METRO_OFF = 0, METRO_ON, METRO_REC };
  void setMetronome(uint8_t mode, uint8_t noteBeat, uint8_t noteBar, uint8_t vel) {
    metroMode_ = mode; metroBeat_ = noteBeat; metroBar_ = noteBar; metroVel_ = vel;
  }
  uint8_t metronomeMode() const { return metroMode_; }
  void setRecordingActive(bool on) { recActive_ = on; }   // for METRO_REC

  // ---- arp display (main loop): the grid slot that played last (0..15) or
  // -1 while the track's arp does not run
  // song grid: the row that plays now, -1 when not playing in grid mode
  void gridChanged() { gridRow_ = -1; }           // the grid or its mode changed: apply again
  int16_t gridRowNow() const { return (running_ && mode_ == USEQ_PLAY_SONG && st_->song().gridMode) ? gridRow_ : -1; }
  int16_t arpEuclidPos(uint8_t t) const {
    if (t >= USEQ_NUM_TRACKS || !isRunning()) return -1;
    const ArpRun& a = run_[t].arp;
    if (!a.active || a.slot == 0) return -1;
    return (int16_t)((a.slot - 1) % 16);
  }

  // ---- mute matrix (main loop) -------------------------------------------
  void requestMute(uint8_t track, bool mute, uint8_t when);   // UseqMuteWhen
  bool mutePending(uint8_t track) const { return track < USEQ_NUM_TRACKS && pendMute_[track] != 0; }
  // MIDI activity per track for the UI: the counter changes with every
  // note-on and note-off; last note and its destination for name displays
  uint8_t activity(uint8_t t) const { return t < USEQ_NUM_TRACKS ? act_[t] : 0; }
  uint8_t lastNote(uint8_t t) const { return t < USEQ_NUM_TRACKS ? lastNote_[t] : 0; }
  uint8_t lastDest(uint8_t t) const { return t < USEQ_NUM_TRACKS ? lastDest_[t] : 0; }
  // note-ons only (like the Live Sequencer's activeNotes: a note-off just ends the highlight)
  uint8_t noteOnCount(uint8_t t) const { return t < USEQ_NUM_TRACKS ? onCnt_[t] : 0; }
  uint8_t lastLayer(uint8_t t) const { return t < USEQ_NUM_TRACKS ? lastLayer_[t] : 0; }
  bool    lastWasOneShot(uint8_t t) const { return t < USEQ_NUM_TRACKS && lastOneShot_[t]; }
  // layers of a track with notes sounding right now (one-shot drums have no voices)
  uint8_t heldLayers(uint8_t t) const;
  uint8_t heldCount(uint8_t t, uint8_t layer) const;     // notes of this layer sounding now
  // TAPE1-4 (own voices): note-ons (counter), last note, one-shot, notes sounding now
  uint8_t tapeNoteOnCount(uint8_t n) const { return n < USEQ_NUM_LAYERS ? tapeOnCnt_[n] : 0; }
  uint8_t tapeLastNote(uint8_t n) const { return n < USEQ_NUM_LAYERS ? tapeLastNote_[n] : 0; }
  bool    tapeLastOneShot(uint8_t n) const { return n < USEQ_NUM_LAYERS && tapeOneShot_[n]; }
  uint8_t tapeHeld(uint8_t n) const { return heldCount((uint8_t)(USEQ_TAPE_VOICE + (n & 3)), n & 3); }
  // layer mutes from automation (song automation and pattern automation)
  uint8_t autoLayerMutes(uint8_t track) const { return track < USEQ_NUM_TRACKS ? run_[track].autoLayerMutes : 0; }
  uint32_t songTick() const { return songStep_ * USEQ_TICKS_PER_STEP + subTick_; }

  // ---- Chord Arranger (main loop) ----------------------------------------
  void setChord(const UseqChordInfo& c);      // also restarts the turn counters
  void clearChord() { chord_.active = 0; }
  const UseqChordInfo& chord() const { return chord_; }

  // ---- Song Arranger (main loop) -----------------------------------------
  void    requestPart(uint8_t part);          // queued, see UseqSong::partSwitch
  uint8_t currentPart() const { return curPart_; }
  uint8_t requestedPart() const { return reqPart_; }

  // ---- live input to the arpeggiator (main loop -> timer) -----------------
  // Notes played into an arp track while running go through the arp.
  void inputNote(uint8_t track, uint8_t note, uint8_t vel, bool on);
  UseqPlayMode playMode() const { return mode_; }

  // ---- clock --------------------------------------------------------------
  void     setBpm(float bpm);
  float    bpm() const { return bpm_; }
  uint32_t tickPeriodUs() const;                    // at the current bpm
  void     setClockMode(UseqClockMode m) { clockMode_ = m; }
  UseqClockMode clockMode() const { return clockMode_; }
  void     midiClockIn();                           // slave: one 24 PPQN clock

  // ---- timer --------------------------------------------------------------
  void tick();

  // ---- main loop housekeeping ---------------------------------------------
  void service();
  // track settings edited while playing (arp settings are copied at start)
  void refreshTrack(uint8_t t);

  // ---- status (any context, values may be one tick old) ------------------
  uint8_t  row() const { return row_; }
  uint16_t rowStep() const { return rowStep_; }
  uint16_t rowLength() const { return rowLen_; }
  uint8_t  subTick() const { return subTick_; }
  uint32_t now() const { return now_; }
  uint32_t songStep() const { return songStep_; }   // absolute step since song row 0
  bool     tapeOnly() const { return tapeOnly_; }
  UseqTrackPos trackPos(uint8_t t) const;
  uint8_t  activeVoices() const;

  // Position where a live recording on this track lands right now
  bool recordPosition(uint8_t track, uint8_t& pattern, uint8_t& step, uint8_t& tick) const;
  // For tape tracks: segment and step (the segment may not exist yet)
  bool tapePosition(uint8_t track, uint8_t& segment, uint8_t& step, uint8_t& tick) const;
  // Steps from song row 0 to the start of a row
  uint32_t rowStartStep(uint8_t row) const;
  // Length of a song row in steps (its longest chain), 0 if empty
  uint16_t lengthOfRow(uint8_t row) const { return rowLenOf(row); }

  // ---- test / diagnostics -------------------------------------------------
  void setRandomSeed(uint32_t s) { rnd_ = s ? s : 1; }

private:
  struct Voice {
    uint32_t off;
    uint32_t start;
    uint8_t  track;
    uint8_t  layer;
    uint8_t  dest;
    uint8_t  note;
    bool     active;
    bool     latched;    // released by the track's next note or HLD 00
  };

  struct ArpRun {
    UseqArpConfig cfg;          // runtime copy, changed by ARP FX
    uint8_t  held[ARP_MAX_HELD];
    uint8_t  heldVel[ARP_MAX_HELD];
    uint32_t heldOff[ARP_MAX_HELD];
    uint8_t  heldCount;
    bool     releasedAll;       // latch: all keys released, next note starts a new set
    uint8_t  seq[ARP_MAX_SEQ];
    uint8_t  seqLen;
    bool     dirty;
    bool     active;
    bool     stopped;           // ARP STOP fx
    uint16_t pos;
    uint16_t slot;              // grid slot counter (euclid, swing)
    uint16_t played;            // since last chord trigger (maxNotes)
    uint8_t  repeatLeft;
    uint32_t grid;              // next grid tick
    uint32_t trigNow;           // tick of the last note step that started the arp
  };

  struct TrackRun {
    uint8_t  chain;
    uint8_t  slot;
    uint8_t  repeatLeft;
    uint8_t  pattern;
    uint8_t  step;
    int8_t   chainTranspose;
    int8_t   fxTranspose;
    uint8_t  slotLayerMask;
    uint8_t  autoLayerMutes;
    bool     autoMuted;
    bool     stepActive;        // pattern chance roll for this step
    uint8_t  insOverride;       // this step, USEQ_NONE = none
    uint8_t  gateOverride;      // this step, 0 = none
    bool     holdStep;          // this step's notes latch
    // cursor into the pattern note list
    uint32_t curVersion;
    uint16_t curIndex;
    uint8_t  curPattern;
    uint8_t  curStep;
    // controllers to reset on stop
    bool     pbTouched;
    bool     sustainTouched;
    bool     pressureTouched;
    ArpRun   arp;
  };

  // playback
  void resetRun(uint8_t t);
  void loadRow(uint8_t row);
  void loadSlot(uint8_t t, uint8_t slot);
  uint16_t chainSteps(uint8_t chain) const;
  uint16_t rowLenOf(uint8_t row) const;
  bool     isTape(uint8_t t) const { return st_->track(t).mode == USEQ_TRACK_TAPE; }
  bool     isLive(uint8_t t) const { return st_->track(t).mode == USEQ_TRACK_LIVE; }
  bool     offGrid(uint8_t t) const { return isTape(t) || isLive(t); }   // not in the song grid
  uint8_t  livePatternOf(uint8_t t) const;
  uint32_t longestLive() const;
  uint32_t freeRunLen() const;
  void     liveSync(uint8_t t);       // LIVE track: its pattern at the song position
  void     tapeSync(uint8_t t);
  uint32_t longestTape() const;
  uint8_t  nextRowIndex(uint8_t row) const;
  bool     rowIsEmpty(uint8_t row) const;
  void stepBegin(uint8_t t);
  void dispatchTick(uint8_t t, uint8_t k);
  void advanceStep();
  void patternWrapped(uint8_t t);
  bool trackAudible(uint8_t t) const;
  uint8_t trackDest(uint8_t t) const;
  int8_t  swingOffset(uint8_t t, uint8_t step) const;
  int16_t totalTranspose(uint8_t t) const;

  // events
  void playEvent(uint8_t t, const UseqNote& n);
  void playNote(uint8_t t, uint8_t layer, uint8_t dest, int16_t note, uint8_t vel, uint32_t len, bool latch);
  void releaseLatched(uint8_t t);
  void releaseLayer(uint8_t t, uint8_t layerBits);
  void releaseTrack(uint8_t t);
  void processVoiceOffs();
  void allNotesOff();
  uint8_t velocityFor(uint8_t t, uint8_t vel);

  // fx
  void applyFx(uint8_t t, const UseqFx& f);
  void queueVoiceFxFor(uint8_t t, uint8_t pattern, uint8_t step);
  void lookAhead(uint8_t t);
  bool peekNext(uint8_t t, uint8_t& pattern, uint8_t& step) const;

  // arp
  void arpReset(uint8_t t, bool clearHeld);
  void arpAdd(uint8_t t, uint8_t note, uint8_t vel, uint32_t off);
  void arpBuild(ArpRun& a);
  void arpTick(uint8_t t);
  bool euclidHit(const ArpRun& a) const;

  uint32_t random32();

  UseqStore* st_ = nullptr;
  UseqOutput* out_ = nullptr;

  volatile bool running_ = false;
  UseqPlayMode  mode_ = USEQ_PLAY_SONG;
  UseqClockMode clockMode_ = USEQ_CLOCK_INTERNAL;
  float    bpm_ = 120.0f;

  uint8_t  patTrack_ = 0;        // pattern mode
  uint8_t  patPattern_ = 0;

  volatile uint32_t now_ = 0;
  volatile uint8_t  subTick_ = 0;
  volatile uint8_t  row_ = 0;
  volatile uint16_t rowStep_ = 0;
  uint16_t rowLen_ = 0;
  volatile uint8_t  clockBudget_ = 0;
  volatile uint32_t songStep_ = 0;
  bool     tapeOnly_ = false;
  volatile uint32_t countIn_ = 0;       // ticks of count-in left
  // mute matrix: 0 = nothing, else (when << 1) | mute, applied by the timer
  volatile uint8_t pendMute_[USEQ_NUM_TRACKS] = { 0 };
  void applyPendingMutes(uint8_t when, int8_t onlyTrack);
  volatile uint8_t curPart_ = USEQ_NONE, reqPart_ = USEQ_NONE;
  UseqChordInfo chord_;
  volatile uint8_t act_[USEQ_NUM_TRACKS] = { 0 };
  volatile uint8_t lastNote_[USEQ_NUM_TRACKS] = { 0 };
  volatile uint8_t lastDest_[USEQ_NUM_TRACKS] = { 0 };
  volatile uint8_t onCnt_[USEQ_NUM_TRACKS] = { 0 };
  volatile uint8_t lastLayer_[USEQ_NUM_TRACKS] = { 0 };
  volatile bool    lastOneShot_[USEQ_NUM_TRACKS] = { false };
  volatile uint8_t chordSeq_ = 0;            // changes with every new chord
  uint8_t harmSeqSeen_ = 0;
  uint8_t chordVoice_ = 0, melodyVoice_ = 0, bassVoice_ = 0, bassLastRoot_ = 0;
  int16_t harmonized(uint8_t t, uint8_t dest, int16_t note);
  uint8_t harmonizeNote(uint8_t note, uint8_t mode);
  // song automation (layer mutes over the song)
  uint16_t sautoIdx_ = 0;
  uint32_t sautoLastTick_ = 0xFFFFFFFFUL;
  uint32_t sautoVer_ = 0xFFFFFFFFUL;
  void songAutoTick(uint32_t songTick);
  // the song track (TAPE1-4): each LIVE track keeps its song recordings in its
  // tape segments, the note's layer is the TAPE layer; played in SONG mode
  // beside the track's loop, with the track's instrument
  void songTapeTick(uint8_t t, uint8_t k);
  // song grid (gridMode): the layers of the LIVE tracks per grid row
  void gridTick();
  uint32_t gridRowSteps() const;   // steps of a grid row (AUTO: the longest LIVE loop)
  int16_t gridRow_ = -1;
  void songTapeEvent(uint8_t t, const UseqNote& e);
  // TAPE1-4: their own tapes, instruments and voices
  void tapeTick(uint8_t tape, uint8_t k);
  void tapeEvent(uint8_t tape, const UseqNote& e);
  void playTapeNote(uint8_t tape, uint8_t dest, int16_t note, uint8_t vel, uint32_t len, bool latch);
  // the longest of TAPE1-4 in steps (worked out in service(), read by the
  // timer): the song position runs on past the song's end while a TAPE still
  // plays or records, as on a tape recorder (the song rows repeat meanwhile)
  volatile uint32_t tapeEnd_ = 0;
  uint8_t  tapeEndCount_ = 0;
  void     updateTapeEnd();
  bool     tapeRolls() const;
  volatile uint8_t tapeOnCnt_[USEQ_NUM_LAYERS] = { 0 };
  volatile uint8_t tapeLastNote_[USEQ_NUM_LAYERS] = { 0 };
  volatile bool    tapeOneShot_[USEQ_NUM_LAYERS] = { false };
  uint8_t partOfRow(uint8_t row) const;
  uint8_t  metroMode_ = METRO_REC, metroBeat_ = 73, metroBar_ = 82, metroVel_ = 127;
  volatile bool recActive_ = false;

  struct InputReq { uint8_t track, note, vel; bool on; };
  static constexpr uint8_t INPUT_QUEUE = 32;
  InputReq inq_[INPUT_QUEUE];
  volatile uint8_t inqHead_ = 0;        // written by main loop
  volatile uint8_t inqTail_ = 0;        // written by timer
  void drainInput();
  void metronomeClick(uint32_t pos);
  void arpRelease(uint8_t t, uint8_t note);

  TrackRun run_[USEQ_NUM_TRACKS];
  Voice    voices_[VOICE_COUNT];

  struct VoiceFxReq { uint8_t dest, cmd, val; };
  VoiceFxReq fxq_[VOICE_FX_QUEUE];
  volatile uint8_t fxqHead_ = 0;   // written by timer
  volatile uint8_t fxqTail_ = 0;   // written by main loop

  uint32_t rnd_ = 0x12345678;
};

extern UseqEngine useqEngine;
