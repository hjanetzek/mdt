// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_engine.cpp : playback engine
// ============================================================================
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_engine.h"
#include "sequencer/unified_seq_tools.h"

UseqEngine useqEngine;

// ---------------------------------------------------------------------------
//  Tables
// ---------------------------------------------------------------------------
const int8_t useq_chord_intervals[USEQ_CHORD_COUNT][8] = {
  { 0, 4, 7, 12, 16, 19, 24, 28 },   // MAJ
  { 0, 3, 7, 12, 15, 19, 24, 27 },   // MIN
  { 0, 4, 7, 10, 12, 16, 19, 22 },   // 7
  { 0, 4, 8, 12, 16, 20, 24, 28 },   // AUG
  { 0, 3, 6, 12, 15, 18, 24, 27 },   // DIM
  { 0, 4, 7, 11, 12, 16, 19, 23 },   // MAJ7
  { 0, 3, 7, 10, 12, 15, 19, 22 },   // MIN7
  { 0, 2, 7, 12, 14, 19, 24, 26 },   // SUS2
  { 0, 5, 7, 12, 17, 19, 24, 29 },   // SUS4
  { 0, 4, 7, 14, 16, 19, 26, 28 },   // ADD9
  { 0, 4, 7, 10, 14, 16, 19, 22 },   // 9
  { 0, 3, 7, 10, 14, 15, 19, 22 },   // MIN9
  { 0, 7, 12, 19, 24, 31, 36, 43 }   // 5 (power)
};

const char useq_chord_names[USEQ_CHORD_COUNT][6] = {
  "MAJ", "MIN", "7", "AUG", "DIM", "MAJ7", "MIN7", "SUS2", "SUS4", "ADD9", "9", "MIN9", "5"
};

uint8_t useq_dest_of(uint8_t device, uint8_t instrument, uint8_t channel) {
  const uint8_t ch = (channel >= 1 && channel <= 16) ? channel : 1;
  switch (device) {
  case USEQ_DEV_MIDI_USB: return USEQ_DEST_USB_BASE + ch - 1;
  case USEQ_DEV_MIDI_DIN: return USEQ_DEST_DIN_BASE + ch - 1;
  case USEQ_DEV_MIDI_INT: return USEQ_DEST_INT_BASE + ch - 1;
  case USEQ_DEV_CV:       return USEQ_DEST_CV;
  default:                return useq_ins_valid(instrument) ? instrument : (uint8_t)USEQ_INS_DRUM;
  }
}

uint8_t useq_track_dest(const UseqTrack& t) {
  return useq_dest_of(t.device, t.instrument, t.channel);
}

// ---------------------------------------------------------------------------
//  TAPE1-4 setup
// ---------------------------------------------------------------------------
UseqTapeCfg useqTapeCfg[USEQ_NUM_LAYERS];

USEQ_FLASHMEM void useq_tape_cfg_reset() {
  for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {
    UseqTapeCfg& c = useqTapeCfg[l];
    c.device = USEQ_DEV_INTERNAL;
    c.instrument = (uint8_t)(USEQ_INS_DX1 + l);         // DX1 .. DX4
    c.channel = 1;
    c.quantize = 0;                                     // as played
  }
}

uint8_t useq_tape_dest(uint8_t tape) {
  const UseqTapeCfg& c = useqTapeCfg[tape & 3];
  return useq_dest_of(c.device, c.instrument, c.channel);
}

static uint16_t useq_lower_bound(const UseqNote* n, uint16_t count, uint32_t key) {
  uint16_t lo = 0, hi = count;
  while (lo < hi) {
    const uint16_t mid = (lo + hi) >> 1;
    if (useq_note_key(n[mid]) < key) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

static uint16_t useq_fx_lower_bound(const UseqFx* f, uint16_t count, uint8_t step) {
  const uint16_t key = useq_fx_key(step, 0);
  uint16_t lo = 0, hi = count;
  while (lo < hi) {
    const uint16_t mid = (lo + hi) >> 1;
    if (useq_fx_key(f[mid].step, f[mid].slot) < key) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

// ============================================================================
//  Setup, clock
// ============================================================================
USEQ_FLASHMEM void UseqEngine::begin(UseqStore* store, UseqOutput* out) {
  st_ = store;
  out_ = out;
  running_ = false;
  memset(voices_, 0, sizeof(voices_));
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) resetRun(t);
}

USEQ_FLASHMEM void UseqEngine::setBpm(float bpm) {
  if (bpm < 20.0f) bpm = 20.0f;
  if (bpm > 300.0f) bpm = 300.0f;
  bpm_ = bpm;
}

USEQ_FLASHMEM uint32_t UseqEngine::tickPeriodUs() const {
  return (uint32_t)(60000000.0f / (bpm_ * (float)USEQ_PPQN));
}

void UseqEngine::midiClockIn() {
  if (clockMode_ != USEQ_CLOCK_SLAVE) return;
  UseqLock lock;
  uint16_t b = (uint16_t)clockBudget_ + USEQ_MIDI_CLOCK_DIVIDER;
  clockBudget_ = (b > 4 * USEQ_MIDI_CLOCK_DIVIDER) ? 4 * USEQ_MIDI_CLOCK_DIVIDER : (uint8_t)b;
}

uint32_t UseqEngine::random32() {
  uint32_t x = rnd_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rnd_ = x;
  return x;
}

// ============================================================================
//  Song structure helpers
// ============================================================================
static uint8_t useq_pattern_len(const UseqStore* st, uint8_t p) {
  if (p >= USEQ_NUM_PATTERNS) return 16;
  uint8_t l = st->header(p).length;
  if (l < 1) l = 1;
  if (l > USEQ_MAX_STEPS) l = USEQ_MAX_STEPS;
  return l;
}

uint16_t UseqEngine::chainSteps(uint8_t c) const {
  const uint8_t n = st_->chainLength(c);
  uint16_t total = 0;
  for (uint8_t s = 0; s < n; s++) {
    const UseqChainSlot& cs = st_->chain(c).slot[s];
    total += (uint16_t)useq_pattern_len(st_, cs.pattern) * (cs.repeat + 1);
  }
  return total;
}

bool UseqEngine::rowIsEmpty(uint8_t row) const {
  if (row >= USEQ_SONG_ROWS) return true;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (offGrid(t)) continue;
    const uint8_t c = st_->songCell(row, t);
    if (c != USEQ_NONE && st_->chainLength(c) > 0) return false;
  }
  return true;
}

uint16_t UseqEngine::rowLenOf(uint8_t row) const {
  uint16_t len = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (offGrid(t)) continue;
    const uint8_t c = st_->songCell(row, t);
    if (c == USEQ_NONE || st_->chainLength(c) == 0) continue;
    const uint16_t cl = chainSteps(c);
    if (cl > len) len = cl;
  }
  return len;
}

USEQ_FLASHMEM uint32_t UseqEngine::rowStartStep(uint8_t row) const {
  uint32_t s = 0;
  for (uint8_t r = 0; r < row && r < USEQ_SONG_ROWS; r++) {
    if (rowIsEmpty(r)) break;
    s += rowLenOf(r);
  }
  return s;
}

uint32_t UseqEngine::longestTape() const {
  uint32_t m = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    if (isTape(t) || st_->track(t).mode == USEQ_TRACK_LIVE) {   // LIVE: older song recordings
      const uint32_t l = st_->tapeLengthSteps(t);
      if (l > m) m = l;
    }
  for (uint8_t n = 0; n < USEQ_NUM_LAYERS; n++) {               // TAPE1-4
    const uint32_t l = st_->tapeLengthSteps(useq_tape_store(n));
    if (l > m) m = l;
  }
  return m;
}

void UseqEngine::tapeSync(uint8_t t) {
  TrackRun& r = run_[t];
  const uint32_t seg = songStep_ / USEQ_TAPE_SEG_STEPS;
  const uint8_t p = (seg < USEQ_TAPE_SEGMENTS) ? st_->tapeSegment(t, (uint8_t)seg) : (uint8_t)USEQ_NONE;
  const uint8_t step = (uint8_t)(songStep_ % USEQ_TAPE_SEG_STEPS);
  if (p != r.pattern) r.curPattern = USEQ_NONE;
  if (step == 0 && !r.arp.cfg.freerun && r.slot != seg) arpReset(t, false);
  r.chain = USEQ_NONE;
  r.slot = (uint8_t)(seg < 255 ? seg : 255);
  r.pattern = p;
  r.step = step;
  r.slotLayerMask = 0x0F;
}

// ---- LIVE tracks: one static pattern, looped by its own length ----------
uint8_t UseqEngine::livePatternOf(uint8_t t) const {
  const uint8_t p = st_->track(t).livePattern;
  return (p != USEQ_NONE && st_->patternIsLive(p)) ? p : (uint8_t)USEQ_NONE;
}

// length of a pass without song grid: the longest tape / LIVE pattern, and
// the song automation (an imported grid song) rounded up to whole LIVE passes
uint32_t UseqEngine::freeRunLen() const {
  const UseqSong& sg = st_->song();
  if (sg.gridMode) {                                   // the song grid: its rows from START to END
    const uint32_t rows = (uint32_t)(sg.gridEnd >= sg.gridStart ? sg.gridEnd - sg.gridStart + 1 : 1);
    return rows * gridRowSteps();
  }
  const uint32_t ll = longestLive();
  // whole LIVE passes of all LIVE tracks together (polyrhythm: their least
  // common multiple, where all of them are at their start again). The song
  // always ends on such a boundary: the LIVE loops restart at the song start,
  // a song end in the middle of a loop would cut it short.
  uint32_t m = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS && m <= 65535; t++) {
    if (!isLive(t) || livePatternOf(t) == USEQ_NONE) continue;
    const uint32_t len = useq_pattern_len(st_, livePatternOf(t));
    if (!m) { m = len; continue; }
    uint32_t a = m, b = len;
    while (b) { const uint32_t r = a % b; a = b; b = r; }
    m = m / a * len;
  }
  if (m > 65535) m = ll;                               // too long: the longest one
  uint32_t lt;
  const uint32_t fl = st_->song().freeLen;           // an imported Live Sequencer song: its length
  if (fl) lt = fl > ll ? fl : ll;
  else {
    lt = longestTape();
    if (ll > lt) lt = ll;
    if (st_->songAutoCount()) {
      const uint32_t a = st_->songAutoEnd() / USEQ_TICKS_PER_STEP + 1;
      if (a > lt) lt = a;
    }
  }
  if (m) lt = ((lt + m - 1) / m) * m;
  return lt;
}

uint32_t UseqEngine::longestLive() const {
  uint32_t m = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (!isLive(t)) continue;
    const uint8_t p = livePatternOf(t);
    if (p != USEQ_NONE && useq_pattern_len(st_, p) > m) m = useq_pattern_len(st_, p);
  }
  return m;
}

void UseqEngine::liveSync(uint8_t t) {
  TrackRun& r = run_[t];
  const uint8_t p = livePatternOf(t);
  if (r.pattern != USEQ_NONE && r.pattern != p) releaseLatched(t);
  r.chain = USEQ_NONE;
  r.slot = 0;
  r.repeatLeft = 0;
  r.chainTranspose = 0;
  r.slotLayerMask = 0x0F;
  r.pattern = p;
  r.curPattern = USEQ_NONE;
  if (p == USEQ_NONE) return;
  const uint8_t len = useq_pattern_len(st_, p);
  r.step = (uint8_t)(mode_ == USEQ_PLAY_SONG ? songStep_ % (len ? len : 1) : 0);
}

uint8_t UseqEngine::partOfRow(uint8_t row) const {
  const UseqSong& s = st_->song();
  for (uint8_t i = 0; i < USEQ_SONG_PARTS; i++)
    if (s.parts[i].startRow != USEQ_NONE && row >= s.parts[i].startRow && row <= s.parts[i].endRow) return i;
  return USEQ_NONE;
}

uint8_t UseqEngine::nextRowIndex(uint8_t row) const {
  const UseqSong& s = st_->song();
  // Song Arranger: the playing part loops; a requested part starts at the
  // part end (or at the next row, partSwitch NEXT_ROW)
  // outside every part: a requested part starts at the next row
  if (s.arranger && curPart_ >= USEQ_SONG_PARTS && reqPart_ < USEQ_SONG_PARTS &&
    s.parts[reqPart_].startRow != USEQ_NONE && !rowIsEmpty(s.parts[reqPart_].startRow))
    return s.parts[reqPart_].startRow;
  if (s.arranger && curPart_ < USEQ_SONG_PARTS && s.parts[curPart_].startRow != USEQ_NONE) {
    const UseqSongPart& cp = s.parts[curPart_];
    const bool atEnd = row >= cp.endRow;
    if (reqPart_ < USEQ_SONG_PARTS && s.parts[reqPart_].startRow != USEQ_NONE &&
      (atEnd || s.partSwitch == USEQ_PARTSW_NEXT_ROW) && !rowIsEmpty(s.parts[reqPart_].startRow))
      return s.parts[reqPart_].startRow;
    if (atEnd) {                                   // CONT row, else the part loops
      const uint8_t to = cp.contRow != USEQ_NONE ? cp.contRow : cp.startRow;
      if (!rowIsEmpty(to)) return to;
    }
    if (!atEnd && !rowIsEmpty((uint8_t)(row + 1))) return (uint8_t)(row + 1);
  }
  const uint8_t restart = (s.loopStart != USEQ_NONE) ? s.loopStart : 0;
  if (s.loopEnd != USEQ_NONE && row >= s.loopEnd) return restart;
  const uint16_t next = (uint16_t)row + 1;
  if (next >= USEQ_SONG_ROWS || rowIsEmpty((uint8_t)next)) return restart;
  return (uint8_t)next;
}

void UseqEngine::loadSlot(uint8_t t, uint8_t slot) {
  TrackRun& r = run_[t];
  const UseqChainSlot& cs = st_->chain(r.chain).slot[slot];
  r.slot = slot;
  r.pattern = cs.pattern;
  r.chainTranspose = cs.transpose;
  r.slotLayerMask = cs.layerMask & 0x0F;
  r.repeatLeft = cs.repeat;
  r.step = 0;
  r.curPattern = USEQ_NONE;
  if (!r.arp.cfg.freerun) arpReset(t, false);
}

void UseqEngine::loadRow(uint8_t row) {
  row_ = row;
  rowStep_ = 0;
  uint16_t len = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    TrackRun& r = run_[t];
    if (offGrid(t)) continue;                // tapes and LIVE tracks run on their own
    const uint8_t c = st_->songCell(row, t);
    if (c == USEQ_NONE || st_->chainLength(c) == 0) {
      if (r.pattern != USEQ_NONE) releaseLatched(t);
      r.chain = USEQ_NONE;
      r.pattern = USEQ_NONE;
      continue;
    }
    r.chain = c;
    loadSlot(t, 0);
    const uint16_t cl = chainSteps(c);
    if (cl > len) len = cl;
  }
  rowLen_ = len ? len : 1;
}

// ============================================================================
//  Transport
// ============================================================================
USEQ_FLASHMEM void UseqEngine::resetRun(uint8_t t) {
  run_[t] = TrackRun();
  run_[t].chain = USEQ_NONE;
  run_[t].pattern = USEQ_NONE;
  run_[t].insOverride = USEQ_NONE;
  run_[t].curPattern = USEQ_NONE;
}
USEQ_FLASHMEM bool UseqEngine::start(uint8_t fromRow, uint8_t countInBars) {
  if (!st_ || !out_ || !st_->isReady()) return false;
  if (running_) stop();

  bool tapeOnly = false;
  if (rowIsEmpty(fromRow)) {
    const uint8_t ls = st_->song().loopStart;
    fromRow = (ls != USEQ_NONE && !rowIsEmpty(ls)) ? ls : 0;
    if (rowIsEmpty(fromRow)) {
      bool anyTape = false, anyLive = false;
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
        if (isTape(t)) anyTape = true;
        if (isLive(t) && livePatternOf(t) != USEQ_NONE) anyLive = true;
      }
      // TAPE1-4: with content, or one in REC (recording from an empty song)
      for (uint8_t n = 0; n < USEQ_NUM_LAYERS; n++)
        if (st_->tapeLengthSteps(useq_tape_store(n)) > 0) anyTape = true;
      if (st_->song().tapeRec < USEQ_NUM_LAYERS) anyTape = true;
      if (!anyLive && (!anyTape || (longestTape() == 0 && !recActive_))) return false;
      tapeOnly = true;                       // no song: play (or record) tapes and LIVE tracks
    }
  }

  mode_ = USEQ_PLAY_SONG;
  tapeOnly_ = tapeOnly;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    resetRun(t);
    run_[t].arp.cfg = st_->track(t).arp;
  }
  now_ = 0;
  subTick_ = 0;
  clockBudget_ = 0;
  fxqHead_ = fxqTail_ = 0;
  updateTapeEnd();
  if (tapeOnly_) {
    row_ = 0;
    rowStep_ = 0;
    const uint32_t lt = freeRunLen();
    rowLen_ = (uint16_t)(lt == 0 ? USEQ_TAPE_SEG_STEPS : (lt > 0xFFFF ? 0xFFFF : lt));
    songStep_ = 0;
  }
  else {
    loadRow(fromRow);
    songStep_ = rowStartStep(fromRow);
  }
  curPart_ = partOfRow(fromRow);
  reqPart_ = USEQ_NONE;
  sautoLastTick_ = 0xFFFFFFFFUL;              // song automation: replay to the start position
  gridRow_ = -1;                              // song grid: the row is applied at the first step
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) run_[t].autoLayerMutes = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (isTape(t)) tapeSync(t);
    else if (isLive(t)) liveSync(t);
  }

  // Song start: drop manual voice changes, then prepare the first step
  out_->resetVoiceFx();
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    if (run_[t].pattern != USEQ_NONE) queueVoiceFxFor(t, run_[t].pattern, run_[t].step);
  service();

  countIn_ = (uint32_t)countInBars * 16u * USEQ_TICKS_PER_STEP;
  inqHead_ = inqTail_ = 0;
  st_->setEngineRunning(true);
  running_ = true;
  if (clockMode_ == USEQ_CLOCK_MASTER) out_->midiRealtime(USEQ_RT_START);
  return true;
}

USEQ_FLASHMEM bool UseqEngine::startPattern(uint8_t track, uint8_t pattern) {
  if (!st_ || !out_ || !st_->isReady()) return false;
  if (track >= USEQ_NUM_TRACKS || pattern >= USEQ_NUM_PATTERNS) return false;
  if (running_) stop();

  mode_ = USEQ_PLAY_PATTERN;
  tapeOnly_ = false;
  songStep_ = 0;
  patTrack_ = track;
  patPattern_ = pattern;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    resetRun(t);
    run_[t].arp.cfg = st_->track(t).arp;
  }
  TrackRun& r = run_[track];
  r.pattern = pattern;
  r.slotLayerMask = 0x0F;
  now_ = 0;
  subTick_ = 0;
  clockBudget_ = 0;
  fxqHead_ = fxqTail_ = 0;
  row_ = 0;
  rowStep_ = 0;
  rowLen_ = useq_pattern_len(st_, pattern);

  out_->resetVoiceFx();
  queueVoiceFxFor(track, pattern, 0);
  service();
  countIn_ = 0;
  inqHead_ = inqTail_ = 0;

  st_->setEngineRunning(true);
  running_ = true;
  if (clockMode_ == USEQ_CLOCK_MASTER) out_->midiRealtime(USEQ_RT_START);
  return true;
}

USEQ_FLASHMEM void UseqEngine::stop() {
  const bool wasRunning = running_;
  running_ = false;
  allNotesOff();
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    TrackRun& r = run_[t];
    const uint8_t dest = trackDest(t);
    if (r.pbTouched)       out_->pitchBend(dest, 0);
    if (r.sustainTouched)  out_->controlChange(dest, 64, 0);
    if (r.pressureTouched) out_->channelPressure(dest, 0);
    r.pbTouched = r.sustainTouched = r.pressureTouched = false;
    arpReset(t, true);
  }
  st_->setEngineRunning(false);
  if (wasRunning && clockMode_ == USEQ_CLOCK_MASTER) out_->midiRealtime(USEQ_RT_STOP);
}

// ============================================================================
//  Tick
// ============================================================================
void UseqEngine::tick() {
  if (!running_) return;

  if (clockMode_ == USEQ_CLOCK_SLAVE) {
    UseqLock lock;
    if (clockBudget_ == 0) return;
    clockBudget_--;
  }

  st_->engineTickBegin();
  drainInput();

  // count-in: only the metronome runs
  if (countIn_ > 0) {
    if (metroMode_ != METRO_OFF && (countIn_ % (USEQ_TICKS_PER_STEP * 4)) == 0) {
      const bool bar = (countIn_ % (USEQ_TICKS_PER_STEP * 16)) == 0;
      const uint8_t n = bar ? metroBar_ : metroBeat_;
      const uint8_t v = bar ? metroVel_ : (uint8_t)(metroVel_ * 3 / 4);
      out_->noteOn(USEQ_INS_DRUM, n, v);
    }
    processVoiceOffs();
    countIn_--;
    if (clockMode_ == USEQ_CLOCK_MASTER && (countIn_ % USEQ_MIDI_CLOCK_DIVIDER) == 0)
      out_->midiRealtime(USEQ_RT_CLOCK);
    return;
  }

  const uint8_t k = subTick_;
  if (k == 0) metronomeClick(mode_ == USEQ_PLAY_SONG ? songStep_ : rowStep_);
  if (mode_ == USEQ_PLAY_SONG) {
    if (st_->song().gridMode) { if (k == 0) gridTick(); }   // grid: the grid alone sets the layers
    else songAutoTick(songStep_ * USEQ_TICKS_PER_STEP + k);
  }

  if (k == 0) {
    if (mode_ == USEQ_PLAY_SONG)
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
        if (isTape(t)) tapeSync(t);
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
      if (run_[t].pattern != USEQ_NONE) stepBegin(t);
  }

  if (k == USEQ_TICKS_PER_STEP / 2)
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
      if (run_[t].pattern != USEQ_NONE) lookAhead(t);

  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    if (run_[t].pattern != USEQ_NONE) dispatchTick(t, k);

  if (mode_ == USEQ_PLAY_SONG && !st_->song().gridMode) {  // the song track (TAPE1-4)
    for (uint8_t n = 0; n < USEQ_NUM_LAYERS; n++) tapeTick(n, k);   // their own tapes
    for (uint8_t t = USEQ_LIVE_FIRST; t < USEQ_NUM_TRACKS; t++)    // older song recordings
      if (st_->track(t).mode == USEQ_TRACK_LIVE) songTapeTick(t, k);
  }

  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    if (run_[t].arp.active) arpTick(t);

  processVoiceOffs();

  if (clockMode_ == USEQ_CLOCK_MASTER && (now_ % USEQ_MIDI_CLOCK_DIVIDER) == 0)
    out_->midiRealtime(USEQ_RT_CLOCK);

  now_++;
  if (++subTick_ >= USEQ_TICKS_PER_STEP) {
    subTick_ = 0;
    advanceStep();
  }
}

void UseqEngine::advanceStep() {
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    TrackRun& r = run_[t];
    if (r.pattern == USEQ_NONE) continue;
    if (mode_ == USEQ_PLAY_SONG && isTape(t)) continue;   // positioned by tapeSync()
    if (++r.step >= useq_pattern_len(st_, r.pattern)) patternWrapped(t);
  }

  rowStep_++;
  songStep_++;
  if (mode_ == USEQ_PLAY_PATTERN) {
    rowLen_ = useq_pattern_len(st_, patPattern_);
    if (rowStep_ >= rowLen_) rowStep_ = 0;
    return;
  }
  if (tapeOnly_) {
    if (rowStep_ >= rowLen_) {
      const uint32_t maxSteps = (uint32_t)USEQ_TAPE_SEGMENTS * USEQ_TAPE_SEG_STEPS;
      if (recActive_ && songStep_ < maxSteps) {
        rowLen_ += USEQ_TAPE_SEG_STEPS;      // recording: the tape keeps rolling
        if (rowLen_ > maxSteps) rowLen_ = (uint16_t)maxSteps;
        return;
      }
      if (st_->song().gridMode && !st_->song().gridLoop) {   // grid without LOOP: the end
        running_ = false;
        allNotesOff();
        return;
      }
      applyPendingMutes(USEQ_MUTE_NEXT_ROW, -1);       // no rows here: the pass restart is the change
      applyPendingMutes(USEQ_MUTE_NEXT_PATTERN, -1);
      rowStep_ = 0;
      songStep_ = 0;
      const uint32_t l = freeRunLen();
      rowLen_ = (uint16_t)(l == 0 ? USEQ_TAPE_SEG_STEPS : (l > 0xFFFF ? 0xFFFF : l));
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)     // the pass starts again: LIVE patterns too
        if (isLive(t)) liveSync(t);
    }
    return;
  }
  if (rowStep_ >= rowLen_) {
    const uint8_t next = nextRowIndex(row_);
    if (rowIsEmpty(next)) {         // song was cleared while playing
      running_ = false;
      allNotesOff();
      return;
    }
    const bool jump = (next != (uint8_t)(row_ + 1));
    applyPendingMutes(USEQ_MUTE_NEXT_ROW, -1);
    applyPendingMutes(USEQ_MUTE_NEXT_PATTERN, -1);   // every pattern restarts here
    loadRow(next);
    if (jump && !tapeRolls()) songStep_ = rowStartStep(next);   // loop or song end (TAPEs: see tapeRolls)
    // the part of the new row; outside every part (e.g. a CONT row after it)
    // the song simply plays on until it enters a part again
    const uint8_t part = partOfRow(next);
    curPart_ = part;
    if (part != USEQ_NONE && part == reqPart_) reqPart_ = USEQ_NONE;   // request fulfilled
  }
}

void UseqEngine::patternWrapped(uint8_t t) {
  TrackRun& r = run_[t];
  applyPendingMutes(USEQ_MUTE_NEXT_PATTERN, (int8_t)t);
  if (mode_ == USEQ_PLAY_PATTERN || r.chain == USEQ_NONE) {
    r.step = 0;
    r.curPattern = USEQ_NONE;
    if (!r.arp.cfg.freerun) arpReset(t, false);
    return;
  }
  if (r.repeatLeft > 0) {
    r.repeatLeft--;
    r.step = 0;
    r.curPattern = USEQ_NONE;
    if (!r.arp.cfg.freerun) arpReset(t, false);
    return;
  }
  uint8_t slot = r.slot + 1;
  if (slot >= st_->chainLength(r.chain)) slot = 0;
  if (st_->chainLength(r.chain) == 0) {   // chain cleared while playing
    r.pattern = USEQ_NONE;
    releaseLatched(t);
    return;
  }
  loadSlot(t, slot);
}

// ============================================================================
//  Per track: step begin, FX, events
// ============================================================================
bool UseqEngine::trackAudible(uint8_t t) const {
  const UseqTrack& trk = st_->track(t);
  if (trk.flags & USEQ_TRK_MUTE) return false;
  if (run_[t].autoMuted) return false;
  if (!(trk.flags & USEQ_TRK_SOLO)) {
    for (uint8_t i = 0; i < USEQ_NUM_TRACKS; i++)
      if (st_->track(i).flags & USEQ_TRK_SOLO) return false;
  }
  return true;
}

uint8_t UseqEngine::trackDest(uint8_t t) const {
  return useq_track_dest(st_->track(t));
}

int16_t UseqEngine::totalTranspose(uint8_t t) const {
  return (int16_t)run_[t].chainTranspose + st_->track(t).transpose + run_[t].fxTranspose;
}

int8_t UseqEngine::swingOffset(uint8_t t, uint8_t step) const {
  const int8_t s = st_->track(t).swing;
  if (s == 0) return 0;
  const uint8_t amount = (uint8_t)((s > 0 ? s : -s) * (USEQ_TICKS_PER_STEP / 2) / 50);
  const bool odd = step & 1;
  if ((s > 0 && odd) || (s < 0 && !odd)) return (int8_t)amount;
  return 0;
}

void UseqEngine::stepBegin(uint8_t t) {
  TrackRun& r = run_[t];
  r.insOverride = USEQ_NONE;
  r.gateOverride = 0;
  r.holdStep = false;

  const uint8_t chance = st_->header(r.pattern).chance;
  r.stepActive = (chance >= 100) || ((random32() % 100) < chance);

  const UseqFx* fx;
  uint16_t count;
  st_->engineFx(r.pattern, fx, count);
  if (!fx || !count) return;
  for (uint16_t i = useq_fx_lower_bound(fx, count, r.step); i < count && fx[i].step == r.step; i++)
    applyFx(t, fx[i]);
}

void UseqEngine::applyFx(uint8_t t, const UseqFx& f) {
  TrackRun& r = run_[t];
  ArpRun& a = r.arp;
  const uint8_t v = f.val;
  const uint8_t dest = (f.target != USEQ_FX_TARGET_TRACK) ? f.target
    : (r.insOverride != USEQ_NONE ? r.insOverride : trackDest(t));

  static const uint8_t arpStyles[4] = { USEQ_ARP_UP, USEQ_ARP_DOWN, USEQ_ARP_UPDOWN, USEQ_ARP_RANDOM };
  // ARP SPEED 0-3 as in the old sequencer, which played its "1/32" with 4 and
  // its "1/64" with 7 notes per step
  static const uint8_t arpRates[4] = { USEQ_Q_16, USEQ_Q_8, USEQ_Q_64, USEQ_Q_128 };

  switch (f.cmd) {
  case USEQ_FX_REV: case USEQ_FX_DLY1: case USEQ_FX_DLY2:
  case USEQ_FX_CHR: case USEQ_FX_PAN:  case USEQ_FX_VOL:
    out_->audioFx(dest, f.cmd, v);
    break;
  case USEQ_FX_TRN:       r.fxTranspose = (int8_t)((int16_t)v - 48); break;
  case USEQ_FX_GAT:       r.gateOverride = v; break;
  case USEQ_FX_HLD:       if (v) r.holdStep = true; else releaseLatched(t); break;
  case USEQ_FX_INS:       r.insOverride = v; break;
  case USEQ_FX_ARP_STOP:  a.stopped = (v != 0); break;
  case USEQ_FX_ARP_STYLE: a.cfg.mode = arpStyles[v & 3]; a.dirty = true; break;
  case USEQ_FX_ARP_SPEED: a.cfg.rate = arpRates[v & 3]; break;
  case USEQ_FX_ARP_LEN:   a.cfg.steps = v; a.dirty = true; break;
  case USEQ_FX_ARP_MAXNT: a.cfg.maxNotes = v; break;
  case USEQ_FX_ARP_OCT:   a.cfg.octShift = (int8_t)((int16_t)(v > 4 ? 4 : v) - 2); a.dirty = true; break;
  case USEQ_FX_ARP_VEL:   a.cfg.velocity = v; break;
  case USEQ_FX_ARP_EUCL: {
    const uint8_t pulses = st_->track(t).arp.euclid;
    a.cfg.euclid = v ? (pulses ? pulses : 5) : 0;
    break;
  }
  case USEQ_FX_ARP_EUOFF: a.cfg.euclidOffs = v & 0x0F; break;
  case USEQ_FX_ARP_RESET: if (v) { a.pos = 0; a.slot = 0; a.played = 0; a.repeatLeft = 0; } break;
  default: break;   // voice/bank/pool: handled ahead in the main loop
  }
}

void UseqEngine::dispatchTick(uint8_t t, uint8_t k) {
  TrackRun& r = run_[t];
  const UseqNote* n;
  uint16_t count;
  uint32_t ver;
  st_->engineNotes(r.pattern, n, count, ver);
  if (!n || !count) return;

  if (r.curPattern != r.pattern || r.curStep != r.step || r.curVersion != ver || r.curIndex > count) {
    r.curIndex = useq_lower_bound(n, count, useq_note_key(r.step, 0, 0, 0, 0));
    r.curPattern = r.pattern;
    r.curStep = r.step;
    r.curVersion = ver;
  }

  const int8_t sw = swingOffset(t, r.step);
  for (uint16_t i = r.curIndex; i < count && n[i].step == r.step; i++) {
    int16_t eff = (int16_t)n[i].tick + sw;
    if (eff > USEQ_TICKS_PER_STEP - 1) eff = USEQ_TICKS_PER_STEP - 1;
    if (eff == k) playEvent(t, n[i]);
  }
}

uint8_t UseqEngine::velocityFor(uint8_t t, uint8_t vel) {
  const UseqTrack& trk = st_->track(t);
  int16_t v = trk.velocity ? trk.velocity : vel;
  const uint8_t var = st_->header(run_[t].pattern).velVar;
  if (var) v += (int16_t)(random32() % (2u * var + 1)) - var;
  if (v < 1) v = 1;
  if (v > 127) v = 127;
  return (uint8_t)v;
}

void UseqEngine::playEvent(uint8_t t, const UseqNote& e) {
  TrackRun& r = run_[t];
  const uint8_t kind = e.kind();

  // Automation ignores layer mutes and track mute (it controls them)
  if (kind == USEQ_KIND_AUTOMATION) {
    if (e.note == USEQ_AUTO_LAYER_MUTES) {
      const uint8_t newly = (e.vel & 0x0F) & ~r.autoLayerMutes;
      r.autoLayerMutes = e.vel & 0x0F;
      if (newly) releaseLayer(t, newly);
    }
    else if (e.note == USEQ_AUTO_TRACK_MUTE) {
      r.autoMuted = (e.vel != 0);
      if (r.autoMuted) releaseTrack(t);
    }
    return;
  }

  const uint8_t layerOk = r.slotLayerMask & ~(st_->track(t).layerMute | r.autoLayerMutes);
  if (!((layerOk >> e.layer()) & 1)) return;
  if (!trackAudible(t)) return;

  const uint8_t dest = (r.insOverride != USEQ_NONE) ? r.insOverride : trackDest(t);

  switch (kind) {
  case USEQ_KIND_CC:
    out_->controlChange(dest, e.note, e.vel);
    if (e.note == 64) r.sustainTouched = true;
    return;
  case USEQ_KIND_PITCHBEND:
    out_->pitchBend(dest, useq_pitchbend_value(e));
    r.pbTouched = true;
    return;
  case USEQ_KIND_CHAN_PRESSURE:
    out_->channelPressure(dest, e.vel);
    r.pressureTouched = true;
    return;
  case USEQ_KIND_POLY_PRESSURE:
    out_->polyPressure(dest, e.note, e.vel);
    return;
  default:
    break;
  }

  if (!r.stepActive) return;

  uint32_t len = e.len;
  bool latch = (e.len == USEQ_LEN_LATCH);
  if (r.gateOverride) {
    len = ((uint32_t)r.gateOverride * USEQ_TICKS_PER_STEP) / 16;
    if (len < 1) len = 1;
    latch = false;
  }
  if (r.holdStep) latch = true;

  const uint8_t vel = velocityFor(t, e.vel);
  const int16_t tr = useq_dest_is_kit(dest) ? 0 : totalTranspose(t);   // kits: the note is the sound

  switch (kind) {
  case USEQ_KIND_NOTE:
    if (e.aux > 0 && e.aux < 100 && (random32() % 100) >= e.aux) return;
    // C8 (108) plays the MicroSynth's noise only: as in the old sequencer it is
    // neither transposed nor harmonized (else it would play a note)
    if (e.note == 108 && !useq_dest_is_kit(dest)) { playNote(t, e.layer(), dest, 108, vel, len, latch); break; }
    playNote(t, e.layer(), dest, harmonized(t, dest, (int16_t)e.note + tr), vel, len, latch);
    break;

  case USEQ_KIND_CHORD: {
    // CHORD / ARP VELOCITY of the track (the old sequencer's chord velocity),
    // 0 = the chord's own velocity
    const uint8_t cv = st_->track(t).arp.velocity ? st_->track(t).arp.velocity : vel;
    const uint8_t type = useq_chord_type(e.aux) % USEQ_CHORD_COUNT;
    // CHORD VOICES of the track (as the old global chord key amount), else the chord's own
    const uint8_t tv = st_->track(t).chordVoices;
    const uint8_t cnt = (tv >= 1 && tv <= 8) ? tv : useq_chord_count(e.aux);
    for (uint8_t i = 0; i < cnt; i++)
      playNote(t, e.layer(), dest, harmonized(t, dest, (int16_t)e.note + tr + useq_chord_intervals[type][i]), cv, len, latch);
    break;
  }

  case USEQ_KIND_PITCHED_DRUM: {
    int16_t pitch = (int16_t)e.note + totalTranspose(t);
    if (pitch < 0) pitch = 0;
    if (pitch > 127) pitch = 127;
    out_->pitchedDrum(e.aux, (uint8_t)pitch, vel);
    onCnt_[t]++;                         // activity: a one-shot note-on
    lastNote_[t] = (uint8_t)pitch;
    lastDest_[t] = USEQ_INS_DRUM;
    lastLayer_[t] = e.layer();
    lastOneShot_[t] = true;
    break;
  }

  default:
    break;
  }
}

// ============================================================================
//  Chord Arranger: harmonizing (timer path, kept in RAM)
//  Port of arranger.cpp: transformNoteToChord, transformNoteToChordMelody,
//  transformBassNote, getChordRootNote - with their turn counters, which a
//  new chord restarts (resetChordTransformation).
// ============================================================================
USEQ_FLASHMEM void UseqEngine::setChord(const UseqChordInfo& c) {
  UseqLock lock;
  chord_ = c;
  chordSeq_++;
}

static int16_t noteInOctave(uint8_t pc, uint8_t in) {     // getNoteInOctave
  const int16_t oct = in / 12;
  int16_t best = pc + oct * 12, bestDist = (int16_t)abs(best - (int16_t)in);
  for (int8_t o = -1; o <= 1; o++) {
    const int16_t octave = oct + o;
    if (octave < 0 || octave > 10) continue;
    const int16_t cand = pc + octave * 12, d = (int16_t)abs(cand - (int16_t)in);
    if (d < bestDist) { bestDist = d; best = cand; }
  }
  return best;
}

uint8_t UseqEngine::harmonizeNote(uint8_t in, uint8_t mode) {
  const UseqChordInfo& c = chord_;
  if (harmSeqSeen_ != chordSeq_) {                    // new chord: counters from the start
    harmSeqSeen_ = chordSeq_;
    chordVoice_ = melodyVoice_ = bassVoice_ = 0;
  }
  const uint8_t tones[4] = { (uint8_t)(c.root % 12), (uint8_t)(c.third % 12), (uint8_t)(c.fifth % 12), (uint8_t)(c.seventh % 12) };
  const uint8_t size = c.hasSeventh ? 4 : 3;
  int16_t out = in;
  switch (mode) {
  case USEQ_HARM_TRANSFORM: {
    const uint8_t i = chordVoice_ % size;
    chordVoice_ = (uint8_t)((chordVoice_ + 1) % size);
    out = noteInOctave(tones[i], in);
    while (out < 36) out += 12;
    while (out > 91) out -= 12;
    break;
  }
  case USEQ_HARM_MELODY: {
    const uint8_t i = melodyVoice_ % size;
    melodyVoice_ = (uint8_t)((melodyVoice_ + 1) % size);
    out = noteInOctave(tones[i], in);
    int16_t best = out, bestDist = (int16_t)abs(out - (int16_t)in);
    if (abs(out + 12 - (int16_t)in) < bestDist && out + 12 <= 91) { bestDist = (int16_t)abs(out + 12 - (int16_t)in); best = out + 12; }
    if (abs(out - 12 - (int16_t)in) < bestDist && out - 12 >= 36) best = out - 12;
    out = best;
    if (out < 36) out += 12;
    if (out > 91) out -= 12;
    if (out < 36) out = 36;
    if (out > 91) out = 91;
    break;
  }
  case USEQ_HARM_BASS: {
    const uint8_t i = bassVoice_ % 2;
    bassVoice_ = (uint8_t)((bassVoice_ + 1) % 2);
    const uint8_t oct = in / 12;
    out = (i == 0 ? tones[0] : tones[2]) + (oct > 4 ? 3 : oct) * 12;
    while (out > 60) out -= 12;
    while (out < 36) out += 12;
    if (bassLastRoot_ != c.root) {                  // always the root after a chord change
      bassLastRoot_ = c.root;
      bassVoice_ = 0;
      out = tones[0] + 36;
    }
    break;
  }
  case USEQ_HARM_ROOT:
    out = noteInOctave(tones[0], in);
    while (out < 36) out += 12;
    while (out > 79) out -= 12;
    break;
  default:
    break;
  }
  return (uint8_t)(out < 0 ? 0 : (out > 127 ? 127 : out));
}

// Chord Arranger: the track's harmonize mode applied to a melodic note
int16_t UseqEngine::harmonized(uint8_t t, uint8_t dest, int16_t note) {
  const uint8_t mode = st_->track(t).harmonize;
  if (!chord_.active || !mode || useq_dest_is_kit(dest) || note < 0 || note > 127) return note;   // kits: not harmonized
  return harmonizeNote((uint8_t)note, mode);
}

// ============================================================================
//  Voices
// ============================================================================
void UseqEngine::playNote(uint8_t t, uint8_t layer, uint8_t dest, int16_t note, uint8_t vel,
  uint32_t len, bool latch) {
  if (note < 0 || note > 127) return;
  if (run_[t].arp.cfg.enabled && !useq_dest_is_kit(dest)) {     // kits: no arp (it would play other keys)
    // a note step of the pattern starts the arp again at full level with its
    // notes (as the old sequencer's arp): the notes of one step together are
    // the new chord, also after an empty step or with the same note again
    ArpRun& a = run_[t].arp;
    if (a.trigNow != now_ + 1) {
      a.trigNow = now_ + 1;                  // + 1: 0 stays "never"
      a.heldCount = 0;
      a.releasedAll = false;
      a.active = false;                      // arpAdd() starts it from the first note
    }
    arpAdd(t, (uint8_t)note, vel, latch ? OFF_NEVER : now_ + (len ? len : 1));
    return;
  }

  act_[t]++;
  onCnt_[t]++;
  lastNote_[t] = (uint8_t)note;
  lastDest_[t] = dest;
  lastLayer_[t] = layer & 3;
  lastOneShot_[t] = useq_dest_is_drum(dest);
  // drum samples / slices: one-shots, no note off. The Synth Drums go through
  // the voices below: their GATED and LOOP keys need the note-off.
  if (useq_dest_is_drum(dest)) {
    out_->noteOn(dest, (uint8_t)note, vel);
    return;
  }

  releaseLatched(t);

  // retrigger of a sounding note on the same destination
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices_[i];
    if (v.active && v.dest == dest && v.note == note) {
      out_->noteOff(v.dest, v.note);
      v.active = false;
    }
  }

  uint8_t slot = VOICE_COUNT;
  uint32_t oldest = OFF_NEVER;
  uint8_t oldestIdx = 0;
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    if (!voices_[i].active) { slot = i; break; }
    if (voices_[i].off < oldest) { oldest = voices_[i].off; oldestIdx = i; }
  }
  if (slot == VOICE_COUNT) {                // steal the one ending first
    slot = oldestIdx;
    out_->noteOff(voices_[slot].dest, voices_[slot].note);
  }

  out_->noteOn(dest, (uint8_t)note, vel);
  Voice& v = voices_[slot];
  v.active = true;
  v.track = t;
  v.layer = layer;
  v.dest = dest;
  v.note = (uint8_t)note;
  v.latched = latch;
  v.start = now_;
  v.off = latch ? OFF_NEVER : now_ + (len ? len : 1);
}

void UseqEngine::releaseLatched(uint8_t t) {
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices_[i];
    // only notes started before this tick: chord notes of the same tick stay
    if (v.active && v.latched && v.track == t && v.off == OFF_NEVER && v.start < now_) {
      v.latched = false;
      v.off = now_;           // released in processVoiceOffs of this tick
    }
  }
}

void UseqEngine::releaseLayer(uint8_t t, uint8_t layerBits) {
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices_[i];
    if (v.active && v.track == t && ((layerBits >> v.layer) & 1)) {
      out_->noteOff(v.dest, v.note);
      v.active = false;
    }
  }
}

// song automation: entries up to the current song tick are applied; after a
// jump (start, loop, song restart) or a change of the entries the state is
// rebuilt from the song start
void UseqEngine::songAutoTick(uint32_t songTick) {
  const uint16_t n = st_->songAutoCount();
  if (!n && sautoIdx_ == 0) return;
  if (songTick < sautoLastTick_ || sautoLastTick_ == 0xFFFFFFFFUL || st_->songAutoVersion() != sautoVer_) {
    sautoVer_ = st_->songAutoVersion();
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) run_[t].autoLayerMutes = 0;
    sautoIdx_ = 0;
    while (sautoIdx_ < n && st_->songAuto(sautoIdx_).tick < songTick) {   // silent replay
      const UseqSongAuto& a = st_->songAuto(sautoIdx_++);
      if (a.songLayer && ((st_->song().tapeMute >> (a.songLayer - 1)) & 1)) continue;   // its TAPE layer is muted
      if (a.mute) run_[a.track].autoLayerMutes |= (uint8_t)(1 << a.layer);
      else run_[a.track].autoLayerMutes &= (uint8_t)~(1 << a.layer);
    }
  }
  sautoLastTick_ = songTick;
  while (sautoIdx_ < n && st_->songAuto(sautoIdx_).tick <= songTick) {
    const UseqSongAuto& a = st_->songAuto(sautoIdx_++);
    if (a.songLayer && ((st_->song().tapeMute >> (a.songLayer - 1)) & 1)) continue;   // its TAPE layer is muted
    if (a.mute) {
      run_[a.track].autoLayerMutes |= (uint8_t)(1 << a.layer);
      releaseLayer(a.track, (uint8_t)(1 << a.layer));
    }
    else {
      run_[a.track].autoLayerMutes &= (uint8_t)~(1 << a.layer);
    }
  }
}

// grid row from the song step; at a new row the layers of every LIVE track
// follow the grid (layers that stop are released at once)
// A grid row is one pass of the loops (the Live Sequencer: numberOfBars).
// AUTO follows the longest LIVE loop, so a row never cuts a loop short when
// its length is changed; BARS 1 / 2 / 4 / 8 fixes it.
uint32_t UseqEngine::gridRowSteps() const {
  const uint8_t b = st_->song().gridBars;
  if (b) return (uint32_t)b * USEQ_STEPS_PER_BAR;
  const uint32_t ll = longestLive();
  return ll ? ll : USEQ_STEPS_PER_BAR;
}

void UseqEngine::gridTick() {
  const UseqSong& sg = st_->song();
  const uint32_t rowSteps = gridRowSteps();
  const uint32_t rows = (uint32_t)(sg.gridEnd >= sg.gridStart ? sg.gridEnd - sg.gridStart + 1 : 1);
  const int16_t row = (int16_t)(sg.gridStart + (songStep_ / (rowSteps ? rowSteps : 16)) % rows);
  if (row == gridRow_ || row >= USEQ_GRID_ROWS) return;
  gridRow_ = row;
  for (uint8_t i = 0; i < USEQ_LIVE_TRACKS; i++) {
    const uint8_t t = (uint8_t)(USEQ_LIVE_FIRST + i);
    const uint8_t mutes = (uint8_t)(~sg.grid[row][i] & 0x0F);
    const uint8_t newly = mutes & ~run_[t].autoLayerMutes;
    run_[t].autoLayerMutes = mutes;
    if (newly) releaseLayer(t, newly);
  }
}

void UseqEngine::songTapeTick(uint8_t t, uint8_t k) {
  const uint32_t seg = songStep_ / USEQ_TAPE_SEG_STEPS;
  if (seg >= USEQ_TAPE_SEGMENTS) return;
  const uint8_t p = st_->tapeSegment(t, (uint8_t)seg);
  if (p == USEQ_NONE) return;
  const UseqNote* n;
  uint16_t count;
  uint32_t ver;
  st_->engineNotes(p, n, count, ver);
  if (!n || !count) return;
  const uint8_t step = (uint8_t)(songStep_ % USEQ_TAPE_SEG_STEPS);
  for (uint16_t i = useq_lower_bound(n, count, useq_note_key(step, 0, 0, 0, 0)); i < count && n[i].step == step; i++)
    if (n[i].tick == k) songTapeEvent(t, n[i]);
}

// older song recordings (in a LIVE track's tape, layer = TAPE1-4), as
// recorded: no layer mutes of the loop, no pattern chance / FX; the TAPE's
// mute, the track's mute / solo, transpose and arp apply
void UseqEngine::songTapeEvent(uint8_t t, const UseqNote& e) {
  const uint8_t sl = e.layer();
  if ((st_->song().tapeMute >> sl) & 1) return;
  if (!trackAudible(t)) return;
  const uint8_t dest = trackDest(t);
  switch (e.kind()) {
  case USEQ_KIND_CC:             out_->controlChange(dest, e.note, e.vel); return;
  case USEQ_KIND_PITCHBEND:      out_->pitchBend(dest, useq_pitchbend_value(e)); return;
  case USEQ_KIND_CHAN_PRESSURE:  out_->channelPressure(dest, e.vel); return;
  case USEQ_KIND_POLY_PRESSURE:  out_->polyPressure(dest, e.note, e.vel); return;
  case USEQ_KIND_NOTE: {
    const UseqTrack& trk = st_->track(t);
    const uint8_t vel = trk.velocity ? trk.velocity : (e.vel ? e.vel : 1);
    const int16_t tr = useq_dest_is_kit(dest) ? 0 : totalTranspose(t);   // kits: the note is the sound
    const bool latch = e.len == USEQ_LEN_LATCH;
    // voice layer 4-7: a mute of the loop's layers does not cut song notes
    playNote(t, (uint8_t)(4 | sl), dest, harmonized(t, dest, (int16_t)e.note + tr), vel, e.len, latch);
    return;
  }
  default: return;
  }
}

// ---------------------------------------------------------------------------
//  TAPE1-4: their own tapes, played at the song step with their instruments.
//  Only the TAPE's mute applies (and a soloed track silences them, as any
//  track that is not soloed); no transpose, arp or harmonizing: as recorded.
// ---------------------------------------------------------------------------
void UseqEngine::tapeTick(uint8_t tape, uint8_t k) {
  if ((st_->song().tapeMute >> tape) & 1) return;
  const uint32_t seg = songStep_ / USEQ_TAPE_SEG_STEPS;
  if (seg >= USEQ_TAPE_SEGMENTS) return;
  const uint8_t p = st_->tapeSegment(useq_tape_store(tape), (uint8_t)seg);
  if (p == USEQ_NONE) return;
  const UseqNote* n;
  uint16_t count;
  uint32_t ver;
  st_->engineNotes(p, n, count, ver);
  if (!n || !count) return;
  const uint8_t step = (uint8_t)(songStep_ % USEQ_TAPE_SEG_STEPS);
  for (uint16_t i = useq_lower_bound(n, count, useq_note_key(step, 0, 0, 0, 0)); i < count && n[i].step == step; i++)
    if (n[i].tick == k) tapeEvent(tape, n[i]);
}

void UseqEngine::tapeEvent(uint8_t tape, const UseqNote& e) {
  for (uint8_t i = 0; i < USEQ_NUM_TRACKS; i++)
    if (st_->track(i).flags & USEQ_TRK_SOLO) return;
  const uint8_t dest = useq_tape_dest(tape);
  switch (e.kind()) {
  case USEQ_KIND_CC:             out_->controlChange(dest, e.note, e.vel); return;
  case USEQ_KIND_PITCHBEND:      out_->pitchBend(dest, useq_pitchbend_value(e)); return;
  case USEQ_KIND_CHAN_PRESSURE:  out_->channelPressure(dest, e.vel); return;
  case USEQ_KIND_POLY_PRESSURE:  out_->polyPressure(dest, e.note, e.vel); return;
  case USEQ_KIND_NOTE:
    playTapeNote(tape, dest, (int16_t)e.note, e.vel ? e.vel : 1, e.len, e.len == USEQ_LEN_LATCH);
    return;
  default: return;
  }
}

// as playNote(), without a track: no arp, no track activity, own voice id
void UseqEngine::playTapeNote(uint8_t tape, uint8_t dest, int16_t note, uint8_t vel, uint32_t len, bool latch) {
  if (note < 0 || note > 127) return;
  tapeOnCnt_[tape & 3]++;                        // activity for the UI
  tapeLastNote_[tape & 3] = (uint8_t)note;
  tapeOneShot_[tape & 3] = useq_dest_is_drum(dest);
  if (useq_dest_is_drum(dest)) {                 // one-shots, no note off
    out_->noteOn(dest, (uint8_t)note, vel);
    return;
  }
  const uint8_t id = (uint8_t)(USEQ_TAPE_VOICE + (tape & 3));
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {    // latched notes of this TAPE end (as releaseLatched)
    Voice& v = voices_[i];
    if (v.active && v.latched && v.track == id && v.off == OFF_NEVER && v.start < now_) {
      v.latched = false;
      v.off = now_;
    }
  }
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {    // retrigger of a sounding note
    Voice& v = voices_[i];
    if (v.active && v.dest == dest && v.note == note) {
      out_->noteOff(v.dest, v.note);
      v.active = false;
    }
  }
  uint8_t slot = VOICE_COUNT;
  uint32_t oldest = OFF_NEVER;
  uint8_t oldestIdx = 0;
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    if (!voices_[i].active) { slot = i; break; }
    if (voices_[i].off < oldest) { oldest = voices_[i].off; oldestIdx = i; }
  }
  if (slot == VOICE_COUNT) {
    slot = oldestIdx;
    out_->noteOff(voices_[slot].dest, voices_[slot].note);
  }
  out_->noteOn(dest, (uint8_t)note, vel);
  Voice& v = voices_[slot];
  v.active = true;
  v.track = id;
  v.layer = (uint8_t)(4 | (tape & 3));
  v.dest = dest;
  v.note = (uint8_t)note;
  v.latched = latch;
  v.start = now_;
  v.off = latch ? OFF_NEVER : now_ + (len ? len : 1);
}

void UseqEngine::releaseTrack(uint8_t t) {
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices_[i];
    if (v.active && v.track == t) {
      out_->noteOff(v.dest, v.note);
      v.active = false;
    }
  }
}

USEQ_FLASHMEM uint8_t UseqEngine::heldLayers(uint8_t t) const {
  uint8_t m = 0;
  for (uint8_t i = 0; i < VOICE_COUNT; i++)
    if (voices_[i].active && voices_[i].track == t) m |= (uint8_t)(1 << (voices_[i].layer & 3));
  return m;
}

USEQ_FLASHMEM uint8_t UseqEngine::heldCount(uint8_t t, uint8_t layer) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < VOICE_COUNT; i++)
    if (voices_[i].active && voices_[i].track == t && (voices_[i].layer & 3) == layer && n < 255) n++;
  return n;
}

void UseqEngine::processVoiceOffs() {
  const uint32_t n = now_;
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices_[i];
    if (v.active && v.off != OFF_NEVER && n >= v.off) {
      out_->noteOff(v.dest, v.note);
      v.active = false;
      if (v.track < USEQ_NUM_TRACKS) act_[v.track]++;
    }
  }
}

void UseqEngine::allNotesOff() {
  for (uint8_t i = 0; i < VOICE_COUNT; i++) {
    Voice& v = voices_[i];
    if (v.active) {
      out_->noteOff(v.dest, v.note);
      v.active = false;
    }
  }
}

USEQ_FLASHMEM uint8_t UseqEngine::activeVoices() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < VOICE_COUNT; i++) if (voices_[i].active) n++;
  return n;
}

// ============================================================================
//  Voice / bank FX look-ahead
// ============================================================================
bool UseqEngine::peekNext(uint8_t t, uint8_t& pattern, uint8_t& step) const {
  const TrackRun& r = run_[t];
  if (mode_ == USEQ_PLAY_SONG && isTape(t)) {
    uint32_t next = songStep_ + 1;
    if ((uint16_t)(rowStep_ + 1) >= rowLen_)
      next = tapeOnly_ ? 0 : rowStartStep(nextRowIndex(row_));
    const uint32_t seg = next / USEQ_TAPE_SEG_STEPS;
    if (seg >= USEQ_TAPE_SEGMENTS) return false;
    pattern = st_->tapeSegment(t, (uint8_t)seg);
    step = (uint8_t)(next % USEQ_TAPE_SEG_STEPS);
    return pattern != USEQ_NONE;
  }
  if (r.pattern == USEQ_NONE) return false;
  const uint8_t len = useq_pattern_len(st_, r.pattern);

  if (mode_ == USEQ_PLAY_PATTERN || r.chain == USEQ_NONE) {
    pattern = r.pattern;
    step = (r.step + 1 < len) ? r.step + 1 : 0;
    return true;
  }
  if ((uint16_t)(rowStep_ + 1) >= rowLen_) {
    const uint8_t nr = nextRowIndex(row_);
    const uint8_t c = st_->songCell(nr, t);
    if (c == USEQ_NONE || st_->chainLength(c) == 0) return false;
    pattern = st_->chain(c).slot[0].pattern;
    step = 0;
    return true;
  }
  if (r.step + 1 < len) {
    pattern = r.pattern;
    step = r.step + 1;
    return true;
  }
  if (r.repeatLeft > 0) {
    pattern = r.pattern;
    step = 0;
    return true;
  }
  uint8_t slot = r.slot + 1;
  if (slot >= st_->chainLength(r.chain)) slot = 0;
  pattern = st_->chain(r.chain).slot[slot].pattern;
  step = 0;
  return pattern != USEQ_NONE;
}

void UseqEngine::lookAhead(uint8_t t) {
  uint8_t p, s;
  if (peekNext(t, p, s)) queueVoiceFxFor(t, p, s);
}

void UseqEngine::queueVoiceFxFor(uint8_t t, uint8_t pattern, uint8_t step) {
  const UseqFx* fx;
  uint16_t count;
  st_->engineFx(pattern, fx, count);
  if (!fx || !count) return;

  uint8_t ins = USEQ_NONE;
  for (uint16_t i = useq_fx_lower_bound(fx, count, step); i < count && fx[i].step == step; i++) {
    const UseqFx& f = fx[i];
    if (f.cmd == USEQ_FX_INS) { ins = f.val; continue; }
    if (f.cmd < USEQ_FX_VOICE_UP || f.cmd > USEQ_FX_VOICE_CLR) continue;
    const uint8_t dest = (f.target != USEQ_FX_TARGET_TRACK) ? f.target
      : (ins != USEQ_NONE ? ins : trackDest(t));
    if (!useq_dest_is_dexed(dest)) continue;
    const uint8_t next = (uint8_t)((fxqHead_ + 1) % VOICE_FX_QUEUE);
    if (next == fxqTail_) return;           // full: drop
    fxq_[fxqHead_] = { dest, f.cmd, f.val };
    fxqHead_ = next;
  }
}

USEQ_FLASHMEM void UseqEngine::service() {
  while (fxqTail_ != fxqHead_) {
    const VoiceFxReq q = fxq_[fxqTail_];
    fxqTail_ = (uint8_t)((fxqTail_ + 1) % VOICE_FX_QUEUE);
    if (out_) out_->voiceFx(q.dest, q.cmd, q.val);
  }
  if (st_) st_->collectGarbage();
  if (st_ && ++tapeEndCount_ >= 32) { tapeEndCount_ = 0; updateTapeEnd(); }   // TAPE1-4 length
}

USEQ_FLASHMEM void UseqEngine::updateTapeEnd() {
  uint32_t m = 0;
  for (uint8_t n = 0; n < USEQ_NUM_LAYERS; n++) {
    const uint32_t l = st_->tapeLengthSteps(useq_tape_store(n));
    if (l > m) m = l;
  }
  tapeEnd_ = m;
}

// The song reached its end (or loop end) and would jump back. A TAPE being
// recorded, or a TAPE with notes still ahead, keeps the song position running
// forward instead: the rows repeat, the tape plays / records on, up to the
// tape's end (512 bars). Not in song grid mode (the TAPEs do not play there).
bool UseqEngine::tapeRolls() const {
  if (st_->song().gridMode) return false;
  if (songStep_ >= (uint32_t)USEQ_TAPE_SEGMENTS * USEQ_TAPE_SEG_STEPS) return false;
  if (recActive_ && st_->song().tapeRec < USEQ_NUM_LAYERS) return true;   // recording into a TAPE
  return songStep_ < tapeEnd_;                                           // a TAPE still plays
}

USEQ_FLASHMEM void UseqEngine::refreshTrack(uint8_t t) {
  if (!st_ || t >= USEQ_NUM_TRACKS) return;
  UseqLock lock;
  ArpRun& a = run_[t].arp;
  const bool wasEnabled = a.cfg.enabled;
  a.cfg = st_->track(t).arp;
  a.dirty = true;
  if (wasEnabled && !a.cfg.enabled) arpReset(t, true);
  // mode / live pattern changed while running
  if (running_ && mode_ == USEQ_PLAY_SONG) {
    if (isLive(t) && run_[t].pattern != livePatternOf(t)) liveSync(t);
    else if (!offGrid(t) && run_[t].chain == USEQ_NONE && run_[t].pattern != USEQ_NONE && !tapeOnly_) {
      releaseLatched(t);                     // left LIVE: back to the song grid at the next row
      run_[t].pattern = USEQ_NONE;
    }
  }
}

// ============================================================================
//  Status
// ============================================================================
USEQ_FLASHMEM UseqTrackPos UseqEngine::trackPos(uint8_t t) const {
  UseqTrackPos p{ USEQ_NONE, 0, USEQ_NONE, 0 };
  if (t >= USEQ_NUM_TRACKS) return p;
  const TrackRun& r = run_[t];
  p.chain = r.chain;
  p.slot = r.slot;
  p.pattern = r.pattern;
  p.step = r.step;
  return p;
}

USEQ_FLASHMEM bool UseqEngine::recordPosition(uint8_t track, uint8_t& pattern, uint8_t& step, uint8_t& tick) const {
  if (!running_ || track >= USEQ_NUM_TRACKS) return false;
  UseqLock lock;
  const TrackRun& r = run_[track];
  if (r.pattern == USEQ_NONE) return false;
  pattern = r.pattern;
  step = r.step;
  tick = subTick_;
  return true;
}

USEQ_FLASHMEM bool UseqEngine::tapePosition(uint8_t track, uint8_t& segment, uint8_t& step, uint8_t& tick) const {
  if (!running_ || track >= USEQ_NUM_TRACKS || mode_ != USEQ_PLAY_SONG) return false;
  UseqLock lock;
  const uint32_t seg = songStep_ / USEQ_TAPE_SEG_STEPS;
  if (seg >= USEQ_TAPE_SEGMENTS) return false;
  segment = (uint8_t)seg;
  step = (uint8_t)(songStep_ % USEQ_TAPE_SEG_STEPS);
  tick = subTick_;
  return true;
}

// ============================================================================
//  Mute matrix and Song Arranger
// ============================================================================
USEQ_FLASHMEM void UseqEngine::requestMute(uint8_t t, bool mute, uint8_t when) {
  if (!st_ || t >= USEQ_NUM_TRACKS) return;
  UseqTrack& trk = st_->track(t);
  // PATT on a track that has no pattern end coming (no pattern running in
  // this row, or a TAPE / LIVE track that only plays its song recordings)
  // would wait for the next row, or forever: it switches at once
  const bool noPatternEnd = run_[t].pattern == USEQ_NONE || (mode_ == USEQ_PLAY_SONG && isTape(t));
  if (when == USEQ_MUTE_NOW || !running_ || (when == USEQ_MUTE_NEXT_PATTERN && noPatternEnd)) {
    pendMute_[t] = 0;
    if (mute) trk.flags |= USEQ_TRK_MUTE;
    else trk.flags &= (uint8_t)~USEQ_TRK_MUTE;
    if (mute) { UseqLock lock; releaseTrack(t); }
    return;
  }
  pendMute_[t] = (uint8_t)((when << 1) | (mute ? 1 : 0));
}

// timer: mutes waiting for this moment (one track at its pattern end, or all at a row change)
void UseqEngine::applyPendingMutes(uint8_t when, int8_t onlyTrack) {
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (onlyTrack >= 0 && t != onlyTrack) continue;
    const uint8_t p = pendMute_[t];
    if (!p || (p >> 1) != when) continue;
    UseqTrack& trk = st_->track(t);
    if (p & 1) { trk.flags |= USEQ_TRK_MUTE; releaseTrack(t); }
    else trk.flags &= (uint8_t)~USEQ_TRK_MUTE;
    pendMute_[t] = 0;
  }
}

USEQ_FLASHMEM void UseqEngine::requestPart(uint8_t part) {
  if (!st_ || part >= USEQ_SONG_PARTS || st_->song().parts[part].startRow == USEQ_NONE) return;
  if (!running_) { curPart_ = part; reqPart_ = USEQ_NONE; return; }
  reqPart_ = part;
}

// ============================================================================
//  Metronome and live input
// ============================================================================
void UseqEngine::metronomeClick(uint32_t pos) {
  if (metroMode_ == METRO_OFF || (metroMode_ == METRO_REC && !recActive_)) return;
  if (pos % 4) return;
  const bool bar = (pos % 16) == 0;
  out_->noteOn(USEQ_INS_DRUM, bar ? metroBar_ : metroBeat_, bar ? metroVel_ : (uint8_t)(metroVel_ * 3 / 4));
}

USEQ_FLASHMEM void UseqEngine::inputNote(uint8_t track, uint8_t note, uint8_t vel, bool on) {
  if (track >= USEQ_NUM_TRACKS) return;
  const uint8_t next = (uint8_t)((inqHead_ + 1) % INPUT_QUEUE);
  if (next == inqTail_) return;                 // full: drop
  inq_[inqHead_] = { track, note, vel, on };
  inqHead_ = next;
}

void UseqEngine::drainInput() {
  while (inqTail_ != inqHead_) {
    const InputReq q = inq_[inqTail_];
    inqTail_ = (uint8_t)((inqTail_ + 1) % INPUT_QUEUE);
    if (!run_[q.track].arp.cfg.enabled) continue;
    if (q.on) arpAdd(q.track, q.note, q.vel, OFF_NEVER);
    else arpRelease(q.track, q.note);
  }
}

void UseqEngine::arpRelease(uint8_t t, uint8_t note) {
  ArpRun& a = run_[t].arp;
  for (uint8_t i = 0; i < a.heldCount; i++)
    if (a.held[i] == note && a.heldOff[i] == OFF_NEVER) a.heldOff[i] = now_;
}

// ============================================================================
//  Arpeggiator
// ============================================================================
void UseqEngine::arpReset(uint8_t t, bool clearHeld) {
  ArpRun& a = run_[t].arp;
  a.pos = 0;
  a.slot = 0;
  a.played = 0;
  a.repeatLeft = 0;
  a.grid = now_;
  if (clearHeld) {
    a.heldCount = 0;
    a.seqLen = 0;
    a.active = false;
    a.releasedAll = false;
    a.dirty = false;
  }
}

void UseqEngine::arpAdd(uint8_t t, uint8_t note, uint8_t vel, uint32_t off) {
  ArpRun& a = run_[t].arp;
  if (a.cfg.latch && a.releasedAll) {      // new chord replaces the latched one
    a.heldCount = 0;
    a.releasedAll = false;
  }
  for (uint8_t i = 0; i < a.heldCount; i++) {
    if (a.held[i] == note) {
      a.heldVel[i] = vel;
      if (off > a.heldOff[i]) a.heldOff[i] = off;
      return;
    }
  }
  if (a.heldCount >= ARP_MAX_HELD) return;
  uint8_t pos = a.heldCount;
  while (pos > 0 && a.held[pos - 1] > note) {
    a.held[pos] = a.held[pos - 1];
    a.heldVel[pos] = a.heldVel[pos - 1];
    a.heldOff[pos] = a.heldOff[pos - 1];
    pos--;
  }
  a.held[pos] = note;
  a.heldVel[pos] = vel;
  a.heldOff[pos] = off;
  a.heldCount++;
  a.dirty = true;
  a.played = 0;
  if (!a.active) {
    a.active = true;
    a.pos = 0;
    a.slot = 0;
    a.repeatLeft = 0;
    a.grid = now_;
  }
}

void UseqEngine::arpBuild(ArpRun& a) {
  uint8_t base[ARP_MAX_SEQ];
  uint8_t nb = 0;
  const uint8_t oct = (a.cfg.octaves < 1) ? 1 : (a.cfg.octaves > 4 ? 4 : a.cfg.octaves);
  for (uint8_t o = 0; o < oct; o++) {
    for (uint8_t i = 0; i < a.heldCount && nb < ARP_MAX_SEQ; i++) {
      const int16_t n = (int16_t)a.held[i] + 12 * ((int16_t)o + a.cfg.octShift);
      if (n >= 0 && n <= 127) base[nb++] = (uint8_t)n;
    }
  }

  uint8_t len = 0;
  auto push = [&](uint8_t n) { if (len < ARP_MAX_SEQ) a.seq[len++] = n; };
  switch (a.cfg.mode) {
  case USEQ_ARP_DOWN:
    for (int16_t i = nb - 1; i >= 0; i--) push(base[i]);
    break;
  case USEQ_ARP_UPDOWN:
    for (uint8_t i = 0; i < nb; i++) push(base[i]);
    for (int16_t i = nb - 2; i >= 1; i--) push(base[i]);
    break;
  case USEQ_ARP_UPDOWN_P:
    for (uint8_t i = 0; i < nb; i++) push(base[i]);
    for (int16_t i = nb - 1; i >= 0; i--) push(base[i]);
    break;
  case USEQ_ARP_DOWNUP:
    for (int16_t i = nb - 1; i >= 0; i--) push(base[i]);
    for (uint8_t i = 1; i + 1 < nb; i++) push(base[i]);
    break;
  case USEQ_ARP_DOWNUP_P:
    for (int16_t i = nb - 1; i >= 0; i--) push(base[i]);
    for (uint8_t i = 0; i < nb; i++) push(base[i]);
    break;
  default:   // UP, RANDOM, CHORD
    for (uint8_t i = 0; i < nb; i++) push(base[i]);
    break;
  }
  if (a.cfg.steps && len > a.cfg.steps) len = a.cfg.steps;
  a.seqLen = len;
  if (len) a.pos %= len;
  else a.pos = 0;
}

bool UseqEngine::euclidHit(const ArpRun& a) const {
  const uint8_t k = a.cfg.euclid;
  if (k == 0 || k >= 16) return true;
  const uint8_t i = (uint8_t)((a.slot + a.cfg.euclidOffs) % 16);
  return ((i * k) % 16) < k;
}

void UseqEngine::arpTick(uint8_t t) {
  TrackRun& r = run_[t];
  ArpRun& a = r.arp;

  // expire held notes
  if (a.cfg.latch) {
    bool allReleased = true;
    for (uint8_t i = 0; i < a.heldCount; i++)
      if (a.heldOff[i] > now_) { allReleased = false; break; }
    if (allReleased) a.releasedAll = true;
  }
  else {
    uint8_t keep = 0;
    for (uint8_t i = 0; i < a.heldCount; i++) {
      if (a.heldOff[i] > now_) {
        a.held[keep] = a.held[i];
        a.heldVel[keep] = a.heldVel[i];
        a.heldOff[keep] = a.heldOff[i];
        keep++;
      }
    }
    if (keep != a.heldCount) { a.heldCount = keep; a.dirty = true; }
  }
  if (a.heldCount == 0) {
    a.active = false;
    a.seqLen = 0;
    return;
  }
  if (a.dirty) {
    arpBuild(a);
    a.dirty = false;
  }

  uint16_t rate = useq_quantize_ticks[a.cfg.rate < USEQ_Q_COUNT ? a.cfg.rate : (uint8_t)USEQ_Q_16];
  if (rate == 0) rate = USEQ_TICKS_PER_STEP;
  uint32_t fireAt = a.grid;
  if ((a.slot & 1) && a.cfg.swing > 0) fireAt += (uint32_t)a.cfg.swing * rate / 200;
  if (now_ < fireAt) return;

  const bool play = !a.stopped && a.seqLen > 0 && euclidHit(a) &&
    (a.cfg.maxNotes == 0 || a.played < a.cfg.maxNotes) && trackAudible(t);
  if (play) {
    uint32_t len = (uint32_t)rate * a.cfg.gate / 100;
    if (len < 1) len = 1;
    uint8_t vel = a.cfg.velocity;
    if (!vel) {
      vel = 1;
      for (uint8_t i = 0; i < a.heldCount; i++) if (a.heldVel[i] > vel) vel = a.heldVel[i];
    }
    // fade out over MAX NOTES (the old sequencer's arp): the first note at
    // full velocity, every further one a step softer
    if (a.cfg.fade && a.cfg.maxNotes > 0 && a.played > 0) {
      const uint16_t f = (uint16_t)vel * (uint16_t)(a.cfg.maxNotes - (a.played < a.cfg.maxNotes ? a.played : a.cfg.maxNotes)) / a.cfg.maxNotes;
      vel = f < 1 ? 1 : (uint8_t)f;
    }
    const uint8_t dest = (r.insOverride != USEQ_NONE) ? r.insOverride : trackDest(t);

    // play through the voice table, bypassing the arp input
    const uint8_t savedEnabled = a.cfg.enabled;
    a.cfg.enabled = 0;
    if (a.cfg.mode == USEQ_ARP_CHORD) {
      for (uint8_t i = 0; i < a.seqLen; i++) playNote(t, 0, dest, a.seq[i], vel, len, false);
      a.pos = 0;
    }
    else {
      const uint8_t idx = (a.cfg.mode == USEQ_ARP_RANDOM) ? (uint8_t)(random32() % a.seqLen) : (uint8_t)a.pos;
      playNote(t, 0, dest, a.seq[idx], vel, len, false);
      if (a.repeatLeft == 0) a.repeatLeft = a.cfg.noteRepeat + 1;
      if (--a.repeatLeft == 0) a.pos = (uint16_t)((a.pos + 1) % a.seqLen);
    }
    a.cfg.enabled = savedEnabled;
    a.played++;
  }

  a.grid += rate;
  a.slot++;
  while (a.grid + rate <= now_) {    // rate became faster: catch up
    a.grid += rate;
    a.slot++;
  }
}

