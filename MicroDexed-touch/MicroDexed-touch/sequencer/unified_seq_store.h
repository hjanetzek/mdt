// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_store.h : storage of all sequencer data
//
//  Threading model
//  ---------------
//  * One writer: the main loop (UI, recording, file loading).
//  * One reader: the sequencer timer callback (engine).
//  * Pattern buffers are never changed in a way the engine could see half
//    done. Inserts in the middle and removals build a new buffer, which is
//    then published (pointer + count + version) inside a very short lock.
//    Old buffers are freed once the engine has finished at least one more
//    tick (retire queue), so the engine never reads freed memory.
//  * Appending at the end of a buffer with free capacity is done in place:
//    the note is written first, the count is published afterwards.
//  * The engine must call engineTickBegin() at the start of every tick and
//    get its pattern pointers through engineNotes() / engineFx() each tick.
//    It should cache indexes together with the version and re-seek with
//    findStepBegin() when the version changed.
//
//  Pointers returned to the main loop (notes(), fx()) stay valid until the
//  main loop itself changes that pattern again.
// ============================================================================
#pragma once
#include "sequencer/unified_seq_types.h"


class UseqStore {
public:
  UseqStore();
  ~UseqStore();

  // ---- lifecycle ---------------------------------------------------------
  bool begin();                 // allocates headers, chains, song, tracks
  void end();                   // frees everything
  void clearAll();              // empty project, keeps allocations
  bool isReady() const { return pat_ != nullptr; }

  // ---- engine side (timer callback) --------------------------------------
  void engineTickBegin() { epoch_++; }
  void setEngineRunning(bool running);
  void engineNotes(uint8_t p, const UseqNote*& out, uint16_t& count, uint32_t& version) const;
  void engineFx(uint8_t p, const UseqFx*& out, uint16_t& count) const;

  // ---- pattern read access (main loop) -----------------------------------
  const UseqNote* notes(uint8_t p) const;
  uint16_t        noteCount(uint8_t p) const;
  const UseqFx* fx(uint8_t p) const;
  uint16_t        fxCount(uint8_t p) const;
  uint32_t        version(uint8_t p) const;
  bool            isPatternEmpty(uint8_t p) const;

  // first index with note.step >= step (== noteCount() if none)
  uint16_t findStepBegin(uint8_t p, uint8_t step) const;
  // number of notes on a step; 'first' receives the first index
  uint16_t stepNotes(uint8_t p, uint8_t step, uint16_t& first) const;
  // index of an exact note or -1
  int32_t  findNote(uint8_t p, uint8_t step, uint8_t tick, UseqNoteKind kind,
    uint8_t note, uint8_t layer) const;

  // ---- note editing -------------------------------------------------------
  int32_t  insertNote(uint8_t p, const UseqNote& n, UseqDupPolicy policy = USEQ_DUP_REPLACE);
  bool     removeNoteAt(uint8_t p, uint16_t idx);
  // replace a note, also when step/tick/note/layer/kind change; returns new index
  int32_t  replaceNoteAt(uint8_t p, uint16_t idx, const UseqNote& n);
  // change fields that do not affect sorting
  bool     setNoteVelocity(uint8_t p, uint16_t idx, uint8_t vel);
  bool     setNoteLength(uint8_t p, uint16_t idx, uint16_t len);
  bool     setNoteAux(uint8_t p, uint16_t idx, uint8_t aux);
  // replace all notes of a pattern at once (any order; sorted here,
  // duplicates keep the louder one). Returns the new count or < 0.
  int32_t  replaceNotes(uint8_t p, const UseqNote* list, uint16_t count);
  // replace all FX at once (any order; slots renumbered per step in the
  // order given, at most USEQ_MAX_FX_PER_STEP per step)
  int32_t  replaceFx(uint8_t p, const UseqFx* list, uint16_t count);
  // remove all notes in steps [fromStep, toStep] whose layer is in layerMask
  uint16_t removeNotes(uint8_t p, uint8_t fromStep, uint8_t toStep, uint8_t layerMask = 0x0F);

  // ---- FX editing (many FX per step, ordered by slot) ---------------------
  uint8_t  stepFx(uint8_t p, uint8_t step, uint16_t& first) const;
  int32_t  findFx(uint8_t p, uint8_t step, uint8_t slot) const;
  int32_t  addFx(uint8_t p, uint8_t step, uint8_t cmd, uint8_t val,
    uint8_t target = USEQ_FX_TARGET_TRACK);        // appends, returns slot
  int32_t  setFx(uint8_t p, uint8_t step, uint8_t slot, uint8_t cmd, uint8_t val,
    uint8_t target = USEQ_FX_TARGET_TRACK);        // cmd NONE removes
  bool     removeFx(uint8_t p, uint8_t step, uint8_t slot);   // later slots move up
  bool     moveFx(uint8_t p, uint8_t step, uint8_t slot, int8_t dir);  // change order
  uint16_t clearFx(uint8_t p, uint8_t fromStep, uint8_t toStep);

  // ---- whole patterns -----------------------------------------------------
  UseqPatternHeader& header(uint8_t p);
  const UseqPatternHeader& header(uint8_t p) const;
  void     touch(uint8_t p);                 // call after editing header fields
  bool     setLength(uint8_t p, uint8_t len); // 1..128, notes beyond are kept
  bool     clearPattern(uint8_t p);
  bool     copyPattern(uint8_t src, uint8_t dst);
  bool     swapPatterns(uint8_t a, uint8_t b);
  // clipboard: a copy of a whole pattern as it is now (kept until the next copy)
  bool     copyToClip(uint8_t p);
  bool     pasteClip(uint8_t dst);
  uint8_t  clipFrom() const { return clip_.valid ? clip_.pattern : USEQ_NONE; }   // the pattern copied
  bool     patternInUse(uint8_t p) const;    // used in any chain
  // empty and unused, or USEQ_NONE
  uint8_t  findFreePattern() const;            // a SONG pattern: 00..99
  uint8_t  findFreeHiddenPattern() const;      // LIVE loop / tape segment: from 254 down

  // ---- undo (one level, a whole pattern) ----------------------------------
  bool     snapshot(uint8_t p);              // call before a destructive edit
  bool     undo();                           // swaps; calling again = redo
  bool     canUndo() const { return undo_.valid; }
  uint8_t  undoPattern() const { return undo_.valid ? undo_.pattern : USEQ_NONE; }
  void     dropUndo();

  // ---- chains -------------------------------------------------------------
  UseqChain& chain(uint8_t c);
  const UseqChain& chain(uint8_t c) const;
  uint8_t  chainLength(uint8_t c) const;     // slots up to the first empty one
  bool     setChainSlot(uint8_t c, uint8_t slot, uint8_t pattern, int8_t transpose = 0,
    uint8_t layerMask = 0x0F, uint8_t repeat = 0);
  bool     clearChainSlot(uint8_t c, uint8_t slot);   // later slots move up
  bool     insertChainSlot(uint8_t c, uint8_t slot, uint8_t pattern);   // later slots move down
  bool     clearChain(uint8_t c);
  bool     chainInUse(uint8_t c) const;      // used in the song
  uint8_t  findFreeChain() const;

  // ---- song ---------------------------------------------------------------
  uint8_t  songCell(uint8_t row, uint8_t track) const;
  bool     setSongCell(uint8_t row, uint8_t track, uint8_t chainId);
  uint16_t songLength() const;               // last used row + 1
  bool     insertSongRow(uint8_t row);       // last row is dropped
  bool     deleteSongRow(uint8_t row);
  bool     clearSongRow(uint8_t row);
  void     clearSong();
  UseqSong& song() { return *song_; }
  const UseqSong& song() const { return *song_; }

  // ---- tape tracks --------------------------------------------------------
  // segment s of a tape track covers tape steps [s*128, s*128+127]
  uint8_t  tapeSegment(uint8_t track, uint8_t seg) const;      // pattern id or USEQ_NONE
  uint8_t  tapeEnsureSegment(uint8_t track, uint8_t seg);      // allocates a pattern if needed
  bool     setTapeSegment(uint8_t track, uint8_t seg, uint8_t pattern);  // loading

  // ---- song automation (layer mutes over the song), sorted by tick -------
  // songLayer: 0 = of the song, 1-4 = recorded in TAPE1-4 (muted with it)
  bool     addSongAuto(uint32_t tick, uint8_t track, uint8_t layer, bool mute, uint8_t songLayer = 0);
  void     clearSongAuto(int16_t track = -1);       // -1 = all tracks
  // entries in [fromTick, toTick) of one track (-1: all tracks)
  uint16_t clearSongAutoRange(int16_t track, uint32_t fromTick, uint32_t toTick);
  bool     removeSongAutoAt(uint16_t index);     // one entry
  // exchange two tracks with everything that belongs to them (settings, song
  // column, tape, song automation); for moving older projects
  void     swapTracks(uint8_t a, uint8_t b);
  uint16_t songAutoCount() const { return sautoCount_; }
  const UseqSongAuto& songAuto(uint16_t i) const { return sauto_[i]; }
  uint32_t songAutoEnd() const { return sautoCount_ ? sauto_[sautoCount_ - 1].tick : 0; }
  uint32_t songAutoVersion() const { return sautoVersion_; }
  void     songAutoChanged() { sautoVersion_++; }   // the engine rebuilds the automation state
  uint32_t tapeLengthSteps(uint8_t track) const;               // up to the last used segment
  void     clearTape(uint8_t track);
  // the song track's layer (TAPE1-4): its mute automation, and with notes its
  // recordings in every LIVE track; returns what was removed
  uint16_t clearSongTapeLayer(uint8_t layer, bool notes);
  bool     patternIsTape(uint8_t p) const;
  // LIVE tracks: one static pattern per track, created on demand
  uint8_t  liveEnsurePattern(uint8_t track);                   // pattern id or USEQ_NONE
  bool     patternIsLive(uint8_t p) const;
  bool     patternIsHidden(uint8_t p) const { return patternIsTape(p) || patternIsLive(p); }

  // ---- tracks -------------------------------------------------------------
  UseqTrack& track(uint8_t t) { return tracks_[t < USEQ_NUM_TRACKS ? t : 0]; }
  const UseqTrack& track(uint8_t t) const { return tracks_[t < USEQ_NUM_TRACKS ? t : 0]; }
  void     resetTracks();

  // ---- memory -------------------------------------------------------------
  uint32_t totalNotes() const { return totalNotes_; }
  uint32_t totalFx() const { return totalFx_; }
  uint32_t noteBudget() const { return USEQ_NOTE_BUDGET; }
  void     collectGarbage();   // frees retired buffers when safe

private:
  struct PatternData {
    UseqNote* notes = nullptr;
    UseqFx* fx = nullptr;
    uint16_t  count = 0;
    uint16_t  cap = 0;
    uint16_t  fxCount = 0;
    uint16_t  fxCap = 0;
    volatile uint32_t version = 0;
    UseqPatternHeader hdr;
  };

  struct UndoData {
    bool      valid = false;
    uint8_t   pattern = USEQ_NONE;
    UseqNote* notes = nullptr;
    UseqFx* fx = nullptr;
    uint16_t  count = 0;
    uint16_t  fxCount = 0;
    UseqPatternHeader hdr;
  };

  struct Retired {
    void* ptr;
    uint32_t epoch;
  };

  bool validP(uint8_t p) const { return pat_ && p < USEQ_NUM_PATTERNS; }

  static uint16_t roundCap(uint32_t n);
  uint16_t lowerBoundKey(const PatternData& d, uint32_t key) const;
  uint16_t lowerBoundFx(const PatternData& d, uint16_t key) const;

  void publishNotes(PatternData& d, UseqNote* buf, uint16_t count, uint16_t cap);
  void publishFx(PatternData& d, UseqFx* buf, uint16_t count, uint16_t cap);
  void retire(void* ptr);
  void freePattern(PatternData& d);

  int32_t insertFxAt(uint8_t p, uint16_t idx, const UseqFx& f);
  int32_t removeFxAt(uint8_t p, uint16_t idx, bool renumber);

  PatternData* pat_ = nullptr;
  UseqChain* chains_ = nullptr;
  UseqSong* song_ = nullptr;
  UseqTrack* tracks_ = nullptr;
  uint8_t(*tape_)[USEQ_TAPE_SEGMENTS] = nullptr;
  UseqSongAuto* sauto_ = nullptr;
  volatile uint16_t sautoCount_ = 0;
  volatile uint32_t sautoVersion_ = 0;     // the engine re-seeks when it changes
  UndoData     undo_;
  UndoData     clip_;                      // never published: its buffers are only read here

  Retired      retired_[USEQ_RETIRE_QUEUE_LEN];
  uint8_t      retiredCount_ = 0;
  volatile uint32_t epoch_ = 0;
  volatile bool engineRunning_ = false;

  uint32_t totalNotes_ = 0;
  uint32_t totalFx_ = 0;
};

extern UseqStore useqStore;
