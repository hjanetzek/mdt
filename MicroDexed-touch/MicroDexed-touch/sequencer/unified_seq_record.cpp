// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_record.cpp : live recording (main loop)
// ============================================================================
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_record.h"

UseqRecorder useqRecorder;

static constexpr int32_t TAPE_SEG_TICKS = (int32_t)USEQ_TAPE_SEG_STEPS * USEQ_TICKS_PER_STEP;

// TAPE1-4: the TAPE being recorded (0..3), -1 = a track. The recorder then
// records into the TAPE's own tape (track_ = useq_tape_store(tape)), in its
// layer, with its REC QUANTIZE and the velocity as played.
static int8_t s_recTape = -1;
USEQ_FLASHMEM void useq_recorder_set_tape(int8_t tape) {
  if (tape >= USEQ_NUM_LAYERS) tape = -1;
  if (tape == s_recTape) return;
  useqRecorder.stop();                  // the take of the other target ends
  s_recTape = tape;
}
USEQ_FLASHMEM static uint8_t recQuantize(const UseqStore* st, uint8_t track) {
  return s_recTape >= 0 ? useqTapeCfg[s_recTape].quantize : st->track(track).quantize;
}

USEQ_FLASHMEM void UseqRecorder::setArmed(bool a) {
  if (armed_ && !a) stop();
  armed_ = a;
  if (eng_) eng_->setRecordingActive(a);
}

USEQ_FLASHMEM void UseqRecorder::setTrack(uint8_t t) {
  if (t >= USEQ_NUM_TRACKS || t == track_) return;
  stop();
  track_ = t;
  wasRecording_ = false;
}

USEQ_FLASHMEM bool UseqRecorder::recording() const {
  return armed_ && eng_ && st_ && eng_->isRunning() && !eng_->inCountIn();
}

USEQ_FLASHMEM bool UseqRecorder::position(Pos& p) const {
  uint8_t a, step, tick;
  // TAPE1-4 in REC: linear into the TAPE's own tape (not in song grid mode:
  // the TAPEs do not play there); a TAPE track of an older project: its tape
  const bool songTape = s_recTape >= 0 && !st_->song().gridMode;
  if ((songTape || (s_recTape < 0 && st_->track(track_).mode == USEQ_TRACK_TAPE)) && eng_->playMode() == USEQ_PLAY_SONG) {
    if (!eng_->tapePosition(track_, a, step, tick)) return false;
    p.tape = true;
    p.pattern = USEQ_NONE;
    p.abs = ((int32_t)a * USEQ_TAPE_SEG_STEPS + step) * USEQ_TICKS_PER_STEP + tick;
    p.lenTicks = 0;
    return true;
  }
  if (s_recTape >= 0) return false;      // a TAPE records only into its tape (song mode, no grid)
  if (!eng_->recordPosition(track_, a, step, tick)) return false;
  p.tape = false;
  p.pattern = a;
  p.abs = (int32_t)step * USEQ_TICKS_PER_STEP + tick;
  p.lenTicks = (int32_t)st_->header(a).length * USEQ_TICKS_PER_STEP;
  return true;
}

USEQ_FLASHMEM int32_t UseqRecorder::quantize(const Pos& p, int32_t abs) const {
  const uint8_t q = recQuantize(st_, track_);
  const int32_t grid = useq_quantize_ticks[q < USEQ_Q_COUNT ? q : 0];
  if (grid <= 0) return abs;
  int32_t r = ((abs + grid / 2) / grid) * grid;
  if (!p.tape && r >= p.lenTicks) r -= p.lenTicks;     // rounded onto the loop end: start
  return r;
}

USEQ_FLASHMEM bool UseqRecorder::insertAt(const Pos& p, int32_t abs, UseqNote n) {
  uint8_t pat = p.pattern;
  int32_t within = abs;
  if (p.tape) {
    const int32_t seg = abs / TAPE_SEG_TICKS;
    if (seg < 0 || seg >= USEQ_TAPE_SEGMENTS) return false;
    pat = st_->tapeEnsureSegment(track_, (uint8_t)seg);
    if (pat == USEQ_NONE) return false;
    within = abs % TAPE_SEG_TICKS;
  }
  n.step = (uint8_t)(within / USEQ_TICKS_PER_STEP);
  n.tick = (uint8_t)(within % USEQ_TICKS_PER_STEP);
  const UseqDupPolicy pol = useq_kind_is_note(n.kind()) ? USEQ_DUP_KEEP_LOUDER : USEQ_DUP_REPLACE;
  return st_->insertNote(pat, n, pol) >= 0;
}

// ---------------------------------------------------------------------------
//  Takes (Live Sequencer): first empty layer, next one after a pass with content
// ---------------------------------------------------------------------------
USEQ_FLASHMEM int8_t UseqRecorder::firstEmptyLayer(uint8_t pattern, uint8_t reserved) const {
  uint8_t used = reserved;
  const UseqNote* n = st_->notes(pattern);
  for (uint16_t i = 0; i < st_->noteCount(pattern) && used != 0x0F; i++) used |= (uint8_t)(1 << n[i].layer());
  for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) if (!((used >> l) & 1)) return (int8_t)l;
  return -1;
}

USEQ_FLASHMEM int8_t UseqRecorder::firstEmptyTapeLayer() const {
  uint8_t used = 0;
  for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
    const uint8_t pat = st_->tapeSegment(track_, sg);
    if (pat == USEQ_NONE) continue;
    const UseqNote* n = st_->notes(pat);
    for (uint16_t i = 0; i < st_->noteCount(pat) && used != 0x0F; i++) used |= (uint8_t)(1 << n[i].layer());
  }
  for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) if (!((used >> l) & 1)) return (int8_t)l;
  return -1;
}

USEQ_FLASHMEM void UseqRecorder::updateTake(const Pos& p) {
  const int32_t cur = p.abs / USEQ_TICKS_PER_STEP;
  if (p.tape) {                                   // TAPE: one take per recording session
    if (!takeTape_) {
      takeTape_ = true;
      tapeLayer_ = s_recTape >= 0 ? s_recTape : firstEmptyTapeLayer();   // a TAPE: its own layer
      takeUsed_ = false;
    }
    takeSong_ = false;
    takeLayer_ = tapeLayer_;
    passPos_ = cur;
    return;
  }
  takeTape_ = false;
  if (st_->track(track_).mode == USEQ_TRACK_PATTERN) {   // SONG: layer 1, no takes
    takeSong_ = true;
    takeLayer_ = 0;
    takePattern_ = p.pattern;
    passPos_ = cur;
    return;
  }
  takeSong_ = false;
  const bool newPattern = p.pattern != takePattern_;
  const bool wrapped = passPos_ >= 0 && cur < passPos_;
  if (newPattern || (wrapped && takeUsed_)) {
    // the finished take counts as used even if its held notes are stored later
    const uint8_t reserved = (!newPattern && takeLayer_ >= 0) ? (uint8_t)(1 << takeLayer_) : 0;
    takePattern_ = p.pattern;
    takeLayer_ = firstEmptyLayer(p.pattern, reserved);
    takeUsed_ = false;
  }
  passPos_ = cur;
}

// a note of the same pitch in the same layer starting within the window: merge
USEQ_FLASHMEM bool UseqRecorder::mergeNearDuplicate(const Pos& p, int32_t abs, const UseqNote& n) {
  uint8_t pat = p.pattern;
  int32_t within = abs;
  if (p.tape) {
    const int32_t seg = abs / TAPE_SEG_TICKS;
    if (seg < 0 || seg >= USEQ_TAPE_SEGMENTS) return false;
    pat = st_->tapeSegment(track_, (uint8_t)seg);
    if (pat == USEQ_NONE) return false;
    within = abs % TAPE_SEG_TICKS;
  }
  const uint8_t q = recQuantize(st_, track_);
  const int32_t grid = useq_quantize_ticks[q < USEQ_Q_COUNT ? q : 0];
  const int32_t window = grid > 0 ? (grid / 4 > 3 ? grid / 4 : 3) : 3;   // 3 ticks ~ 16 ms at 120 BPM
  const int32_t s0 = (within - window) / USEQ_TICKS_PER_STEP, s1 = (within + window) / USEQ_TICKS_PER_STEP;
  for (int32_t sp = s0 < 0 ? 0 : s0; sp <= s1 && sp < USEQ_MAX_STEPS; sp++) {
    uint16_t first;
    const uint16_t cnt = st_->stepNotes(pat, (uint8_t)sp, first);
    for (uint16_t i = first; i < first + cnt; i++) {
      const UseqNote& e = st_->notes(pat)[i];
      if (e.kind() != USEQ_KIND_NOTE || e.note != n.note || e.layer() != n.layer()) continue;
      const int32_t et = (int32_t)e.step * USEQ_TICKS_PER_STEP + e.tick;
      const int32_t d = et > within ? et - within : within - et;
      if (d > window) continue;
      if (n.vel > e.vel) st_->setNoteVelocity(pat, i, n.vel);
      // one note from the earlier start to the later end
      const int32_t start = et < within ? et : within;
      const int32_t endOld = et + (int32_t)e.len, endNew = within + (int32_t)n.len;
      int32_t len = (endOld > endNew ? endOld : endNew) - start;
      if (len > 32000) len = 32000;
      if (len > (int32_t)e.len) st_->setNoteLength(pat, i, (uint16_t)len);
      return true;
    }
  }
  return false;
}

USEQ_FLASHMEM bool UseqRecorder::takeActive() const {
  if (!wasRecording_ || takeTape_) return false;
  if (takeUsed_) return true;
  for (const auto& h : held_) if (h.used) return true;
  return false;
}

// drop what this pass recorded so far (held notes are forgotten, the layer is emptied)
USEQ_FLASHMEM bool UseqRecorder::discardTake() {
  if (!takeActive() || takeLayer_ < 0 || takePattern_ == USEQ_NONE) return false;
  for (auto& h : held_) h.used = false;
  st_->removeNotes(takePattern_, 0, USEQ_MAX_STEPS - 1, (uint8_t)(1 << takeLayer_));
  takeUsed_ = false;
  return true;
}

USEQ_FLASHMEM bool UseqRecorder::takeEvent(uint8_t& layer) {
  if (takeSong_) { layer = 0; takeUsed_ = true; return true; }   // SONG: one layer
  if (takeLayer_ < 0) return false;                       // all 4 layers used
  layer = (uint8_t)takeLayer_;
  if (!takeUsed_) {
    takeUsed_ = true;
    if (s_recTape < 0) st_->track(track_).layerMute &= (uint8_t)~(1 << layer);   // the new layer is unmuted
  }
  return true;
}

// ---------------------------------------------------------------------------
USEQ_FLASHMEM bool UseqRecorder::noteOn(uint8_t note, uint8_t vel) {
  if (!recording() || vel == 0) return false;
  Pos p;
  if (!position(p)) return false;
  updateTake(p);
  uint8_t layer;
  if (!takeEvent(layer)) return false;
  for (auto& h : held_) {
    if (h.used && h.note == note) h.used = false;    // repeated note-on: restart
  }
  for (auto& h : held_) {
    if (h.used) continue;
    const uint8_t fixed = s_recTape >= 0 ? 0 : st_->track(track_).velocity;   // a TAPE: as played
    h.used = true;
    h.layer = layer;
    h.note = note;
    h.vel = fixed ? fixed : vel;
    h.raw = p.abs;
    h.on = p;
    h.on.abs = quantize(p, p.abs);
    return true;
  }
  return false;
}

USEQ_FLASHMEM bool UseqRecorder::noteOff(uint8_t note) {
  for (auto& h : held_) {
    if (!h.used || h.note != note) continue;
    h.used = false;
    Pos now;
    int32_t len = USEQ_TICKS_PER_STEP;
    if (eng_->isRunning() && position(now)) {
      if (h.on.tape) {
        len = now.abs - h.raw;
      }
      else if (now.pattern == h.on.pattern) {
        len = now.abs - h.raw;
        if (len <= 0) len += h.on.lenTicks;            // looped while held
      }
      else {
        len = (h.on.lenTicks - h.raw) + now.abs;       // into the next pattern
      }
    }
    if (len < 1) len = 1;
    if (len > 32000) len = 32000;
    const UseqNote n = useq_make_note(0, 0, h.note, h.vel, (uint16_t)len, h.layer);   // into its own take
    if (mergeNearDuplicate(h.on, h.on.abs, n)) { recorded_++; return true; }        // bounce / double trigger
    if (!insertAt(h.on, h.on.abs, n)) return false;
    recorded_++;
    return true;
  }
  return false;
}

USEQ_FLASHMEM bool UseqRecorder::recordController(UseqNoteKind kind, uint8_t num, uint8_t v1, uint8_t v2, uint16_t key) {
  if (!recording() || !cfg.recordControllers) return false;
  if (key < 130) {
    const uint16_t v = (uint16_t)((v1 << 7) | v2);
    if (lastCtl_[key] == v) return false;               // unchanged value
    lastCtl_[key] = v;
  }
  Pos p;
  if (!position(p)) return false;
  updateTake(p);
  uint8_t layer;
  if (!takeEvent(layer)) return false;
  UseqNote n = useq_make_note(0, 0, num, v1, 0, layer, kind, v2);
  return insertAt(p, p.abs, n);
}

USEQ_FLASHMEM bool UseqRecorder::controlChange(uint8_t cc, uint8_t value) {
  return recordController(USEQ_KIND_CC, cc & 0x7F, value & 0x7F, 0, cc & 0x7F);
}

USEQ_FLASHMEM bool UseqRecorder::pitchBend(int16_t bend) {
  const UseqNote pb = useq_make_pitchbend(0, 0, bend);
  return recordController(USEQ_KIND_PITCHBEND, 0, pb.vel, pb.aux, 128);
}

USEQ_FLASHMEM bool UseqRecorder::channelPressure(uint8_t value) {
  return recordController(USEQ_KIND_CHAN_PRESSURE, 0, value & 0x7F, 0, 129);
}

USEQ_FLASHMEM bool UseqRecorder::polyPressure(uint8_t note, uint8_t value) {
  return recordController(USEQ_KIND_POLY_PRESSURE, note & 0x7F, value & 0x7F, 0, 0xFFFF);
}

// ---------------------------------------------------------------------------
USEQ_FLASHMEM void UseqRecorder::stop() {
  for (auto& h : held_) {
    if (!h.used) continue;
    noteOff(h.note);          // uses the position if still running, else one step
  }
  wasRecording_ = false;
  passPos_ = -1;
  takePattern_ = USEQ_NONE;
  takeLayer_ = -1;
  takeUsed_ = false;
  takeTape_ = false;
  takeSong_ = false;
  tapeLayer_ = -1;
}

USEQ_FLASHMEM void UseqRecorder::service() {
  if (!st_ || !eng_) return;
  const bool rec = recording();
  if (!rec) {
    if (wasRecording_) stop();
    return;
  }
  Pos p;
  if (!position(p)) return;
  if (!wasRecording_) {                  // recording starts now: the first take
    wasRecording_ = true;
    memset(lastCtl_, 0xFF, sizeof(lastCtl_));
    takePattern_ = USEQ_NONE;
    passPos_ = -1;
  }
  updateTake(p);                         // new pass / next pattern of the chain
}

