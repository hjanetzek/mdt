// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_store.cpp : storage of all sequencer data
// ============================================================================
#include "sequencer/unified_seq_config.h"


#include "sequencer/unified_seq_store.h"
#include "sequencer/unified_seq_engine.h"   // TAPE1-4 setup (useqTapeCfg)
#include <new>

// ---------------------------------------------------------------------------
//  Platform globals
// ---------------------------------------------------------------------------
#if defined(__IMXRT1062__) || defined(MDT_BLACKBOX)
#elif defined(ESP32)
portMUX_TYPE useq_mux = portMUX_INITIALIZER_UNLOCKED;
#elif __has_include("useq_platform.h")
#else
std::recursive_mutex useq_mutex;
#endif

UseqStore useqStore;

// ---------------------------------------------------------------------------
//  Tables
// ---------------------------------------------------------------------------
const char useq_fx_names[USEQ_FX_COUNT][3] = {
  "--", "RV", "D1", "D2", "CH", "PN", "VL", "TR", "GT", "HL",
  "AS", "AY", "AD", "AL", "AN", "AO", "AV", "AE", "AF", "AR",
  "V+", "V-", "VS", "BS", "PS", "VC", "IN"
};

const uint8_t useq_fx_param_max[USEQ_FX_COUNT] = {
  0, 100, 100, 100, 100, 127, 100, 96, 16, 1,
  1, 3, 3, 16, 22, 4, 127, 1, 15, 1,
  0, 0, 31, 99, 99, 0, USEQ_INS_PLUGIN_LAST   // FX INS: an instrument code (unified_seq_types.h)
};

const uint8_t useq_fx_param_default[USEQ_FX_COUNT] = {
  0, 0, 0, 0, 0, 64, 100, 48, 16, 0,
  0, 0, 0, 8, 22, 2, 100, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0
};

const uint8_t useq_quantize_ticks[USEQ_Q_COUNT] = { 0, 6, 12, 16, 24, 32, 48, 96, 3 };

// ============================================================================
//  Lifecycle
// ============================================================================
USEQ_FLASHMEM UseqStore::UseqStore() {}
USEQ_FLASHMEM UseqStore::~UseqStore() { end(); }

USEQ_FLASHMEM bool UseqStore::begin() {
  if (pat_) return true;

  pat_ = (PatternData*)useq_malloc(sizeof(PatternData) * USEQ_NUM_PATTERNS);
  chains_ = (UseqChain*)useq_malloc(sizeof(UseqChain) * USEQ_NUM_CHAINS);
  song_ = (UseqSong*)useq_malloc(sizeof(UseqSong));
  tracks_ = (UseqTrack*)useq_malloc(sizeof(UseqTrack) * USEQ_NUM_TRACKS);
  tape_ = (uint8_t(*)[USEQ_TAPE_SEGMENTS])useq_malloc(USEQ_NUM_TRACKS * USEQ_TAPE_SEGMENTS);
  sauto_ = (UseqSongAuto*)useq_malloc(sizeof(UseqSongAuto) * USEQ_SONG_AUTO_MAX);
  sautoCount_ = 0;

  if (!pat_ || !chains_ || !song_ || !tracks_ || !tape_ || !sauto_) {
    useq_free(pat_); useq_free(chains_); useq_free(song_); useq_free(tracks_); useq_free(tape_); useq_free(sauto_);
    pat_ = nullptr; chains_ = nullptr; song_ = nullptr; tracks_ = nullptr; tape_ = nullptr; sauto_ = nullptr;
    return false;
  }
  memset(tape_, USEQ_NONE, USEQ_NUM_TRACKS * USEQ_TAPE_SEGMENTS);

  for (uint16_t i = 0; i < USEQ_NUM_PATTERNS; i++) new (&pat_[i]) PatternData();
  for (uint16_t i = 0; i < USEQ_NUM_CHAINS; i++)   new (&chains_[i]) UseqChain();
  new (song_) UseqSong();
  for (uint8_t i = 0; i < USEQ_NUM_TRACKS; i++)    new (&tracks_[i]) UseqTrack();

  clearSong();
  resetTracks();
  return true;
}

USEQ_FLASHMEM void UseqStore::end() {
  if (!pat_) return;
  engineRunning_ = false;
  dropUndo();
  for (uint16_t i = 0; i < USEQ_NUM_PATTERNS; i++) freePattern(pat_[i]);
  collectGarbage();
  useq_free(pat_); useq_free(chains_); useq_free(song_); useq_free(tracks_); useq_free(tape_); useq_free(sauto_);
  pat_ = nullptr; chains_ = nullptr; song_ = nullptr; tracks_ = nullptr; tape_ = nullptr; sauto_ = nullptr;
  sautoCount_ = 0;
  totalNotes_ = 0;
  totalFx_ = 0;
}

USEQ_FLASHMEM void UseqStore::clearAll() {
  if (!pat_) return;
  dropUndo();
  for (uint16_t i = 0; i < USEQ_NUM_PATTERNS; i++) {
    freePattern(pat_[i]);
    pat_[i].hdr = UseqPatternHeader();
    pat_[i].version++;
  }
  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++) chains_[c] = UseqChain();
  memset(tape_, USEQ_NONE, USEQ_NUM_TRACKS * USEQ_TAPE_SEGMENTS);
  sautoCount_ = 0;
  sautoVersion_++;
  clearSong();
  resetTracks();
}

USEQ_FLASHMEM void UseqStore::resetTracks() {
  if (!tracks_) return;
  // one drum track first, then the melodic instruments
  static const uint8_t defaults[8] = {
    USEQ_INS_DRUM, USEQ_INS_DX1, USEQ_INS_DX2, USEQ_INS_EPIANO,
    USEQ_INS_MSYNTH1, USEQ_INS_MSYNTH2, USEQ_INS_BRAIDS, USEQ_INS_MSP1
  };
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    tracks_[t] = UseqTrack();
    const uint8_t i = (uint8_t)(t % USEQ_SONG_TRACKS);                 // the same order in both parts
    tracks_[t].instrument = (i < 8) ? defaults[i] : (uint8_t)USEQ_INS_DRUM;
    tracks_[t].channel = (i % 16) + 1;
    if (useq_is_live_track(t)) tracks_[t].mode = USEQ_TRACK_LIVE;     // the LIVE part
  }
}

// ============================================================================
//  Retire queue
// ============================================================================
USEQ_FLASHMEM void UseqStore::setEngineRunning(bool running) {
  engineRunning_ = running;
  if (!running) collectGarbage();
}

USEQ_FLASHMEM void UseqStore::collectGarbage() {
  uint8_t keep = 0;
  for (uint8_t i = 0; i < retiredCount_; i++) {
    // Two epochs later the engine has surely left the tick that may have
    // been reading the old buffer.
    if (!engineRunning_ || (uint32_t)(epoch_ - retired_[i].epoch) >= 2) {
      useq_free(retired_[i].ptr);
    }
    else {
      retired_[keep++] = retired_[i];
    }
  }
  retiredCount_ = keep;
}

USEQ_FLASHMEM void UseqStore::retire(void* ptr) {
  if (!ptr) return;
  if (!engineRunning_) {
    useq_free(ptr);
    return;
  }
  collectGarbage();
  while (retiredCount_ >= USEQ_RETIRE_QUEUE_LEN) {
    useq_wait();               // engine ticks meanwhile
    collectGarbage();
  }
  retired_[retiredCount_].ptr = ptr;
  retired_[retiredCount_].epoch = epoch_;
  retiredCount_++;
}

USEQ_FLASHMEM void UseqStore::freePattern(PatternData& d) {
  UseqNote* n = d.notes;
  UseqFx* f = d.fx;
  uint16_t  oldCount = d.count;
  uint16_t  oldFx = d.fxCount;
  {
    UseqLock lock;
    d.notes = nullptr; d.count = 0; d.cap = 0;
    d.fx = nullptr;    d.fxCount = 0; d.fxCap = 0;
    d.version++;
  }
  totalNotes_ -= oldCount;
  totalFx_ -= oldFx;
  retire(n);
  retire(f);
}

// ============================================================================
//  Helpers
// ============================================================================
uint16_t UseqStore::roundCap(uint32_t n) {
  uint32_t c = 8;
  while (c < n) c <<= 1;
  if (c > USEQ_MAX_NOTES_PER_PATTERN) c = USEQ_MAX_NOTES_PER_PATTERN;
  return (uint16_t)c;
}

uint16_t UseqStore::lowerBoundKey(const PatternData& d, uint32_t key) const {
  uint16_t lo = 0, hi = d.count;
  while (lo < hi) {
    uint16_t mid = (lo + hi) >> 1;
    if (useq_note_key(d.notes[mid]) < key) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

uint16_t UseqStore::lowerBoundFx(const PatternData& d, uint16_t key) const {
  uint16_t lo = 0, hi = d.fxCount;
  while (lo < hi) {
    uint16_t mid = (lo + hi) >> 1;
    if (useq_fx_key(d.fx[mid].step, d.fx[mid].slot) < key) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

USEQ_FLASHMEM void UseqStore::publishNotes(PatternData& d, UseqNote* buf, uint16_t count, uint16_t cap) {
  UseqNote* old = d.notes;
  {
    UseqLock lock;
    d.notes = buf;
    d.count = count;
    d.cap = cap;
    d.version++;
  }
  if (old != buf) retire(old);
}

USEQ_FLASHMEM void UseqStore::publishFx(PatternData& d, UseqFx* buf, uint16_t count, uint16_t cap) {
  UseqFx* old = d.fx;
  {
    UseqLock lock;
    d.fx = buf;
    d.fxCount = count;
    d.fxCap = cap;
    d.version++;
  }
  if (old != buf) retire(old);
}

// ============================================================================
//  Engine access
// ============================================================================
void UseqStore::engineNotes(uint8_t p, const UseqNote*& out, uint16_t& count, uint32_t& ver) const {
  if (!validP(p)) { out = nullptr; count = 0; ver = 0; return; }
  UseqLock lock;
  out = pat_[p].notes;
  count = pat_[p].count;
  ver = pat_[p].version;
}

void UseqStore::engineFx(uint8_t p, const UseqFx*& out, uint16_t& count) const {
  if (!validP(p)) { out = nullptr; count = 0; return; }
  UseqLock lock;
  out = pat_[p].fx;
  count = pat_[p].fxCount;
}

// ============================================================================
//  Pattern read access
// ============================================================================
const UseqNote* UseqStore::notes(uint8_t p) const { return validP(p) ? pat_[p].notes : nullptr; }
uint16_t UseqStore::noteCount(uint8_t p) const { return validP(p) ? pat_[p].count : 0; }
const UseqFx* UseqStore::fx(uint8_t p) const { return validP(p) ? pat_[p].fx : nullptr; }
uint16_t UseqStore::fxCount(uint8_t p) const { return validP(p) ? pat_[p].fxCount : 0; }
uint32_t UseqStore::version(uint8_t p) const { return validP(p) ? pat_[p].version : 0; }

bool UseqStore::isPatternEmpty(uint8_t p) const {
  return !validP(p) || (pat_[p].count == 0 && pat_[p].fxCount == 0);
}

USEQ_FLASHMEM uint16_t UseqStore::findStepBegin(uint8_t p, uint8_t step) const {
  if (!validP(p)) return 0;
  return lowerBoundKey(pat_[p], useq_note_key(step, 0, 0, 0, 0));
}

USEQ_FLASHMEM uint16_t UseqStore::stepNotes(uint8_t p, uint8_t step, uint16_t& first) const {
  first = 0;
  if (!validP(p) || step >= USEQ_MAX_STEPS) return 0;
  const PatternData& d = pat_[p];
  first = lowerBoundKey(d, useq_note_key(step, 0, 0, 0, 0));
  uint16_t i = first;
  while (i < d.count && d.notes[i].step == step) i++;
  return i - first;
}

USEQ_FLASHMEM int32_t UseqStore::findNote(uint8_t p, uint8_t step, uint8_t tick, UseqNoteKind kind,
  uint8_t note, uint8_t layer) const {
  if (!validP(p)) return -1;
  const PatternData& d = pat_[p];
  const uint32_t key = useq_note_key(step, tick, kind, note, layer);
  uint16_t i = lowerBoundKey(d, key);
  if (i < d.count && useq_note_key(d.notes[i]) == key) return i;
  return -1;
}

// ============================================================================
//  Note editing
// ============================================================================
static bool useq_note_valid(const UseqNote& n) {
  return n.step < USEQ_MAX_STEPS && n.tick < USEQ_TICKS_PER_STEP &&
    n.kind() < USEQ_KIND_COUNT && n.note < 128 && n.vel < 128;
}

USEQ_FLASHMEM int32_t UseqStore::insertNote(uint8_t p, const UseqNote& n, UseqDupPolicy policy) {
  if (!validP(p) || !useq_note_valid(n)) return USEQ_ERR_RANGE;
  PatternData& d = pat_[p];
  const uint32_t key = useq_note_key(n);
  const uint16_t idx = lowerBoundKey(d, key);

  // Duplicate: same step, tick, kind, note and layer
  if (idx < d.count && useq_note_key(d.notes[idx]) == key) {
    if (policy == USEQ_DUP_KEEP) return idx;
    if (policy == USEQ_DUP_KEEP_LOUDER && n.vel <= d.notes[idx].vel) return idx;
    UseqLock lock;
    d.notes[idx] = n;
    d.version++;
    return idx;
  }

  if (d.count >= USEQ_MAX_NOTES_PER_PATTERN || totalNotes_ >= USEQ_NOTE_BUDGET)
    return USEQ_ERR_FULL;

  // Fast path: append at the end, in place
  if (idx == d.count && d.count < d.cap) {
    d.notes[idx] = n;                       // write before publishing count
    UseqLock lock;
    d.count++;
    d.version++;
    totalNotes_++;
    return idx;
  }

  // Copy and swap
  const uint16_t cap = roundCap((uint32_t)d.count + 1);
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * cap);
  if (!buf) return USEQ_ERR_NOMEM;
  if (idx) memcpy(buf, d.notes, sizeof(UseqNote) * idx);
  buf[idx] = n;
  if (d.count > idx) memcpy(buf + idx + 1, d.notes + idx, sizeof(UseqNote) * (d.count - idx));
  publishNotes(d, buf, d.count + 1, cap);
  totalNotes_++;
  return idx;
}

USEQ_FLASHMEM bool UseqStore::removeNoteAt(uint8_t p, uint16_t idx) {
  if (!validP(p)) return false;
  PatternData& d = pat_[p];
  if (idx >= d.count) return false;

  if (idx == d.count - 1) {                 // last one: just shrink
    UseqLock lock;
    d.count--;
    d.version++;
    totalNotes_--;
    return true;
  }

  const uint16_t newCount = d.count - 1;
  const uint16_t cap = roundCap(newCount);
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * cap);
  if (!buf) return false;
  if (idx) memcpy(buf, d.notes, sizeof(UseqNote) * idx);
  memcpy(buf + idx, d.notes + idx + 1, sizeof(UseqNote) * (newCount - idx));
  publishNotes(d, buf, newCount, cap);
  totalNotes_--;
  return true;
}

USEQ_FLASHMEM int32_t UseqStore::replaceNoteAt(uint8_t p, uint16_t idx, const UseqNote& n) {
  if (!validP(p) || !useq_note_valid(n)) return USEQ_ERR_RANGE;
  PatternData& d = pat_[p];
  if (idx >= d.count) return USEQ_ERR_RANGE;

  const uint32_t newKey = useq_note_key(n);
  if (useq_note_key(d.notes[idx]) == newKey) {   // order unchanged
    UseqLock lock;
    d.notes[idx] = n;
    d.version++;
    return idx;
  }

  // Build: all notes except idx, then n at its sorted place. A note that
  // already has the new key is replaced (the result has one note less).
  const uint16_t cap = roundCap(d.count);
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * cap);
  if (!buf) return USEQ_ERR_NOMEM;

  uint16_t out = 0;
  int32_t  pos = -1;
  bool     droppedDup = false;
  for (uint16_t i = 0; i < d.count; i++) {
    if (i == idx) continue;
    const uint32_t k = useq_note_key(d.notes[i]);
    if (pos < 0 && k >= newKey) {
      pos = out;
      buf[out++] = n;
      if (k == newKey) { droppedDup = true; continue; }
    }
    buf[out++] = d.notes[i];
  }
  if (pos < 0) { pos = out; buf[out++] = n; }

  publishNotes(d, buf, out, cap);
  if (droppedDup) totalNotes_--;
  return pos;
}

USEQ_FLASHMEM bool UseqStore::setNoteVelocity(uint8_t p, uint16_t idx, uint8_t vel) {
  if (!validP(p) || idx >= pat_[p].count || vel > 127) return false;
  UseqLock lock;
  pat_[p].notes[idx].vel = vel;
  pat_[p].version++;
  return true;
}

USEQ_FLASHMEM bool UseqStore::setNoteLength(uint8_t p, uint16_t idx, uint16_t len) {
  if (!validP(p) || idx >= pat_[p].count) return false;
  UseqLock lock;
  pat_[p].notes[idx].len = len;
  pat_[p].version++;
  return true;
}

USEQ_FLASHMEM bool UseqStore::setNoteAux(uint8_t p, uint16_t idx, uint8_t aux) {
  if (!validP(p) || idx >= pat_[p].count) return false;
  UseqLock lock;
  pat_[p].notes[idx].aux = aux;
  pat_[p].version++;
  return true;
}

// stable merge sort (flash, no library templates in RAM1)
template <typename T, typename Less>
USEQ_FLASHMEM static bool useq_stable_sort(T* a, uint16_t n, Less less) {
  if (n < 2) return true;
  T* tmp = (T*)useq_malloc(sizeof(T) * n);
  if (!tmp) {                                 // no memory: insertion sort
    for (uint16_t i = 1; i < n; i++) {
      T v = a[i];
      uint16_t j = i;
      while (j > 0 && less(v, a[j - 1])) { a[j] = a[j - 1]; j--; }
      a[j] = v;
    }
    return true;
  }
  for (uint32_t w = 1; w < n; w *= 2) {
    for (uint32_t lo = 0; lo < n; lo += 2 * w) {
      const uint32_t mid = lo + w < n ? lo + w : n;
      const uint32_t hi = lo + 2 * w < n ? lo + 2 * w : n;
      uint32_t i = lo, j = mid, k = lo;
      while (i < mid && j < hi) tmp[k++] = less(a[j], a[i]) ? a[j++] : a[i++];
      while (i < mid) tmp[k++] = a[i++];
      while (j < hi) tmp[k++] = a[j++];
    }
    memcpy(a, tmp, sizeof(T) * n);
  }
  useq_free(tmp);
  return true;
}

USEQ_FLASHMEM static bool useq_note_less(const UseqNote& a, const UseqNote& b) {
  return useq_note_key(a) < useq_note_key(b);
}
USEQ_FLASHMEM static bool useq_fx_less(const UseqFx& a, const UseqFx& b) {
  return a.step != b.step ? a.step < b.step : a.slot < b.slot;
}

USEQ_FLASHMEM int32_t UseqStore::replaceNotes(uint8_t p, const UseqNote* list, uint16_t count) {
  if (!validP(p)) return USEQ_ERR_RANGE;
  PatternData& d = pat_[p];
  if (count > USEQ_MAX_NOTES_PER_PATTERN) return USEQ_ERR_FULL;
  if (count == 0) {
    totalNotes_ -= d.count;
    publishNotes(d, nullptr, 0, 0);
    return 0;
  }
  if ((uint32_t)totalNotes_ - d.count + count > USEQ_NOTE_BUDGET) return USEQ_ERR_FULL;

  const uint16_t cap = roundCap(count);
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * cap);
  if (!buf) return USEQ_ERR_NOMEM;
  uint16_t n = 0;
  for (uint16_t i = 0; i < count; i++)
    if (useq_note_valid(list[i])) buf[n++] = list[i];
  useq_stable_sort(buf, n, useq_note_less);
  uint16_t out = 0;                       // drop duplicates, keep the louder
  for (uint16_t i = 0; i < n; i++) {
    if (out && useq_note_key(buf[out - 1]) == useq_note_key(buf[i])) {
      if (buf[i].vel > buf[out - 1].vel) buf[out - 1] = buf[i];
      continue;
    }
    buf[out++] = buf[i];
  }
  totalNotes_ = totalNotes_ - d.count + out;
  publishNotes(d, buf, out, cap);
  return out;
}

USEQ_FLASHMEM int32_t UseqStore::replaceFx(uint8_t p, const UseqFx* list, uint16_t count) {
  if (!validP(p)) return USEQ_ERR_RANGE;
  PatternData& d = pat_[p];
  if (count > USEQ_MAX_FX_PER_PATTERN) return USEQ_ERR_FULL;
  if (count == 0) {
    totalFx_ -= d.fxCount;
    publishFx(d, nullptr, 0, 0);
    return 0;
  }
  uint16_t cap = 8;
  while (cap < count) cap <<= 1;
  UseqFx* buf = (UseqFx*)useq_malloc(sizeof(UseqFx) * cap);
  if (!buf) return USEQ_ERR_NOMEM;
  uint16_t n = 0;
  for (uint16_t i = 0; i < count; i++)
    if (list[i].step < USEQ_MAX_STEPS && list[i].cmd != USEQ_FX_NONE && list[i].cmd < USEQ_FX_COUNT)
      buf[n++] = list[i];
  useq_stable_sort(buf, n, useq_fx_less);
  uint16_t out = 0;
  uint8_t slot = 0;
  for (uint16_t i = 0; i < n; i++) {
    if (out && buf[out - 1].step == buf[i].step) {
      if (slot >= USEQ_MAX_FX_PER_STEP) continue;
    }
    else {
      slot = 0;
    }
    buf[out] = buf[i];
    buf[out].slot = slot++;
    out++;
  }
  totalFx_ = totalFx_ - d.fxCount + out;
  publishFx(d, buf, out, cap);
  return out;
}

USEQ_FLASHMEM uint16_t UseqStore::removeNotes(uint8_t p, uint8_t fromStep, uint8_t toStep, uint8_t layerMask) {
  if (!validP(p) || fromStep > toStep) return 0;
  PatternData& d = pat_[p];
  if (d.count == 0) return 0;

  uint16_t removed = 0;
  for (uint16_t i = 0; i < d.count; i++) {
    const UseqNote& n = d.notes[i];
    if (n.step >= fromStep && n.step <= toStep && ((layerMask >> n.layer()) & 1)) removed++;
  }
  if (removed == 0) return 0;

  const uint16_t newCount = d.count - removed;
  if (newCount == 0) {
    publishNotes(d, nullptr, 0, 0);
    totalNotes_ -= removed;
    return removed;
  }

  const uint16_t cap = roundCap(newCount);
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * cap);
  if (!buf) return 0;
  uint16_t out = 0;
  for (uint16_t i = 0; i < d.count; i++) {
    const UseqNote& n = d.notes[i];
    if (n.step >= fromStep && n.step <= toStep && ((layerMask >> n.layer()) & 1)) continue;
    buf[out++] = n;
  }
  publishNotes(d, buf, out, cap);
  totalNotes_ -= removed;
  return removed;
}

// ============================================================================
//  FX editing
// ============================================================================
USEQ_FLASHMEM uint8_t UseqStore::stepFx(uint8_t p, uint8_t step, uint16_t& first) const {
  first = 0;
  if (!validP(p)) return 0;
  const PatternData& d = pat_[p];
  first = lowerBoundFx(d, useq_fx_key(step, 0));
  uint16_t i = first;
  while (i < d.fxCount && d.fx[i].step == step) i++;
  return (uint8_t)(i - first);
}

USEQ_FLASHMEM int32_t UseqStore::findFx(uint8_t p, uint8_t step, uint8_t slot) const {
  if (!validP(p)) return -1;
  const PatternData& d = pat_[p];
  const uint16_t key = useq_fx_key(step, slot);
  uint16_t i = lowerBoundFx(d, key);
  if (i < d.fxCount && useq_fx_key(d.fx[i].step, d.fx[i].slot) == key) return i;
  return -1;
}

USEQ_FLASHMEM int32_t UseqStore::insertFxAt(uint8_t p, uint16_t idx, const UseqFx& f) {
  PatternData& d = pat_[p];
  if (d.fxCount >= USEQ_MAX_FX_PER_PATTERN) return USEQ_ERR_FULL;

  if (idx == d.fxCount && d.fxCount < d.fxCap) {   // append in place
    d.fx[idx] = f;
    UseqLock lock;
    d.fxCount++;
    d.version++;
    totalFx_++;
    return idx;
  }

  uint16_t cap = 8;
  while (cap < (uint32_t)d.fxCount + 1) cap <<= 1;
  if (cap > USEQ_MAX_FX_PER_PATTERN) cap = USEQ_MAX_FX_PER_PATTERN;
  UseqFx* buf = (UseqFx*)useq_malloc(sizeof(UseqFx) * cap);
  if (!buf) return USEQ_ERR_NOMEM;
  if (idx) memcpy(buf, d.fx, sizeof(UseqFx) * idx);
  buf[idx] = f;
  if (d.fxCount > idx) memcpy(buf + idx + 1, d.fx + idx, sizeof(UseqFx) * (d.fxCount - idx));
  publishFx(d, buf, d.fxCount + 1, cap);
  totalFx_++;
  return idx;
}

USEQ_FLASHMEM int32_t UseqStore::removeFxAt(uint8_t p, uint16_t idx, bool renumber) {
  PatternData& d = pat_[p];
  if (idx >= d.fxCount) return USEQ_ERR_RANGE;
  const uint8_t step = d.fx[idx].step;
  const uint16_t newCount = d.fxCount - 1;

  if (newCount == 0) {
    publishFx(d, nullptr, 0, 0);
    totalFx_--;
    return 0;
  }

  uint16_t cap = 8;
  while (cap < newCount) cap <<= 1;
  UseqFx* buf = (UseqFx*)useq_malloc(sizeof(UseqFx) * cap);
  if (!buf) return USEQ_ERR_NOMEM;
  uint16_t out = 0;
  for (uint16_t i = 0; i < d.fxCount; i++) {
    if (i == idx) continue;
    buf[out] = d.fx[i];
    if (renumber && i > idx && buf[out].step == step) buf[out].slot--;
    out++;
  }
  publishFx(d, buf, out, cap);
  totalFx_--;
  return 0;
}

USEQ_FLASHMEM int32_t UseqStore::addFx(uint8_t p, uint8_t step, uint8_t cmd, uint8_t val, uint8_t target) {
  if (!validP(p) || step >= USEQ_MAX_STEPS || cmd == USEQ_FX_NONE || cmd >= USEQ_FX_COUNT)
    return USEQ_ERR_RANGE;
  uint16_t first;
  const uint8_t n = stepFx(p, step, first);
  if (n >= USEQ_MAX_FX_PER_STEP) return USEQ_ERR_FULL;
  if (val > useq_fx_param_max[cmd]) val = useq_fx_param_max[cmd];
  UseqFx f{ step, n, cmd, val, target, 0 };
  int32_t r = insertFxAt(p, first + n, f);
  return (r < 0) ? r : n;
}

USEQ_FLASHMEM int32_t UseqStore::setFx(uint8_t p, uint8_t step, uint8_t slot, uint8_t cmd,
  uint8_t val, uint8_t target) {
  if (!validP(p) || step >= USEQ_MAX_STEPS || cmd >= USEQ_FX_COUNT) return USEQ_ERR_RANGE;
  const int32_t idx = findFx(p, step, slot);

  if (cmd == USEQ_FX_NONE) {
    if (idx >= 0) removeFxAt(p, (uint16_t)idx, true);
    return slot;
  }
  if (val > useq_fx_param_max[cmd]) val = useq_fx_param_max[cmd];

  if (idx >= 0) {                           // update in place
    PatternData& d = pat_[p];
    UseqLock lock;
    d.fx[idx].cmd = cmd;
    d.fx[idx].val = val;
    d.fx[idx].target = target;
    d.version++;
    return slot;
  }

  uint16_t first;
  const uint8_t n = stepFx(p, step, first);
  if (slot != n) return USEQ_ERR_RANGE;     // slots stay contiguous
  return addFx(p, step, cmd, val, target);
}

USEQ_FLASHMEM bool UseqStore::removeFx(uint8_t p, uint8_t step, uint8_t slot) {
  const int32_t idx = findFx(p, step, slot);
  if (idx < 0) return false;
  return removeFxAt(p, (uint16_t)idx, true) >= 0;
}

USEQ_FLASHMEM bool UseqStore::moveFx(uint8_t p, uint8_t step, uint8_t slot, int8_t dir) {
  const int32_t a = findFx(p, step, slot);
  if (a < 0) return false;
  const int16_t otherSlot = (int16_t)slot + (dir < 0 ? -1 : 1);
  if (otherSlot < 0) return false;
  const int32_t b = findFx(p, step, (uint8_t)otherSlot);
  if (b < 0) return false;

  PatternData& d = pat_[p];
  UseqLock lock;
  UseqFx tmp = d.fx[a];
  d.fx[a].cmd = d.fx[b].cmd; d.fx[a].val = d.fx[b].val;
  d.fx[a].target = d.fx[b].target; d.fx[a].flags = d.fx[b].flags;
  d.fx[b].cmd = tmp.cmd; d.fx[b].val = tmp.val;
  d.fx[b].target = tmp.target; d.fx[b].flags = tmp.flags;
  d.version++;
  return true;
}

USEQ_FLASHMEM uint16_t UseqStore::clearFx(uint8_t p, uint8_t fromStep, uint8_t toStep) {
  if (!validP(p) || fromStep > toStep) return 0;
  PatternData& d = pat_[p];
  uint16_t removed = 0;
  for (uint16_t i = 0; i < d.fxCount; i++)
    if (d.fx[i].step >= fromStep && d.fx[i].step <= toStep) removed++;
  if (removed == 0) return 0;

  const uint16_t newCount = d.fxCount - removed;
  if (newCount == 0) {
    publishFx(d, nullptr, 0, 0);
    totalFx_ -= removed;
    return removed;
  }
  uint16_t cap = 8;
  while (cap < newCount) cap <<= 1;
  UseqFx* buf = (UseqFx*)useq_malloc(sizeof(UseqFx) * cap);
  if (!buf) return 0;
  uint16_t out = 0;
  for (uint16_t i = 0; i < d.fxCount; i++)
    if (!(d.fx[i].step >= fromStep && d.fx[i].step <= toStep)) buf[out++] = d.fx[i];
  publishFx(d, buf, out, cap);
  totalFx_ -= removed;
  return removed;
}

// ============================================================================
//  Whole patterns
// ============================================================================
UseqPatternHeader& UseqStore::header(uint8_t p) {
  return pat_[p < USEQ_NUM_PATTERNS ? p : 0].hdr;
}
const UseqPatternHeader& UseqStore::header(uint8_t p) const {
  return pat_[p < USEQ_NUM_PATTERNS ? p : 0].hdr;
}

USEQ_FLASHMEM void UseqStore::touch(uint8_t p) {
  if (!validP(p)) return;
  UseqLock lock;
  pat_[p].version++;
}

USEQ_FLASHMEM bool UseqStore::setLength(uint8_t p, uint8_t len) {
  if (!validP(p) || len < 1 || len > USEQ_MAX_STEPS) return false;
  if (pat_[p].hdr.flags & USEQ_PAT_TAPE) return false;   // tape segments are fixed
  UseqLock lock;
  pat_[p].hdr.length = len;
  pat_[p].version++;
  return true;
}

USEQ_FLASHMEM bool UseqStore::clearPattern(uint8_t p) {
  if (!validP(p)) return false;
  freePattern(pat_[p]);
  return true;
}

// New content for a pattern: whether it is a LIVE / TAPE pattern belongs to the
// pattern itself (its track points to it) and never moves with the content.
USEQ_FLASHMEM static UseqPatternHeader useq_keep_role(const UseqPatternHeader& content, const UseqPatternHeader& own) {
  UseqPatternHeader h = content;
  h.flags = own.flags;
  if (own.flags & USEQ_PAT_TAPE) h.length = own.length;                 // tape segments are fixed
  if (own.flags != content.flags) {
    if (own.flags) h.viewHint = own.viewHint;
    else if (h.viewHint == USEQ_VIEW_LIVE) h.viewHint = USEQ_VIEW_INST;
  }
  return h;
}

USEQ_FLASHMEM bool UseqStore::copyPattern(uint8_t src, uint8_t dst) {
  if (!validP(src) || !validP(dst) || src == dst) return false;
  const PatternData& s = pat_[src];
  PatternData& d = pat_[dst];

  if ((uint32_t)totalNotes_ - d.count + s.count > USEQ_NOTE_BUDGET) return false;

  UseqNote* nb = nullptr;
  UseqFx* fb = nullptr;
  uint16_t  ncap = 0, fcap = 0;
  if (s.count) {
    ncap = roundCap(s.count);
    nb = (UseqNote*)useq_malloc(sizeof(UseqNote) * ncap);
    if (!nb) return false;
    memcpy(nb, s.notes, sizeof(UseqNote) * s.count);
  }
  if (s.fxCount) {
    fcap = 8;
    while (fcap < s.fxCount) fcap <<= 1;
    fb = (UseqFx*)useq_malloc(sizeof(UseqFx) * fcap);
    if (!fb) { useq_free(nb); return false; }
    memcpy(fb, s.fx, sizeof(UseqFx) * s.fxCount);
  }

  totalNotes_ = totalNotes_ - d.count + s.count;
  totalFx_ = totalFx_ - d.fxCount + s.fxCount;
  publishNotes(d, nb, s.count, ncap);
  publishFx(d, fb, s.fxCount, fcap);
  {
    UseqLock lock;
    d.hdr = useq_keep_role(s.hdr, d.hdr);
  }
  return true;
}

USEQ_FLASHMEM bool UseqStore::copyToClip(uint8_t p) {
  if (!validP(p)) return false;
  const PatternData& d = pat_[p];
  UndoData u;
  u.pattern = p;
  u.count = d.count;
  u.fxCount = d.fxCount;
  u.hdr = d.hdr;
  if (d.count) {
    u.notes = (UseqNote*)useq_malloc(sizeof(UseqNote) * d.count);
    if (!u.notes) return false;
    memcpy(u.notes, d.notes, sizeof(UseqNote) * d.count);
  }
  if (d.fxCount) {
    u.fx = (UseqFx*)useq_malloc(sizeof(UseqFx) * d.fxCount);
    if (!u.fx) { useq_free(u.notes); return false; }
    memcpy(u.fx, d.fx, sizeof(UseqFx) * d.fxCount);
  }
  u.valid = true;
  useq_free(clip_.notes);
  useq_free(clip_.fx);
  clip_ = u;
  return true;
}

USEQ_FLASHMEM bool UseqStore::pasteClip(uint8_t dst) {
  if (!validP(dst) || !clip_.valid) return false;
  PatternData& d = pat_[dst];
  if ((uint32_t)totalNotes_ - d.count + clip_.count > USEQ_NOTE_BUDGET) return false;
  UseqNote* nb = nullptr;
  UseqFx* fb = nullptr;
  uint16_t  ncap = 0, fcap = 0;
  if (clip_.count) {
    ncap = roundCap(clip_.count);
    nb = (UseqNote*)useq_malloc(sizeof(UseqNote) * ncap);
    if (!nb) return false;
    memcpy(nb, clip_.notes, sizeof(UseqNote) * clip_.count);
  }
  if (clip_.fxCount) {
    fcap = 8;
    while (fcap < clip_.fxCount) fcap <<= 1;
    fb = (UseqFx*)useq_malloc(sizeof(UseqFx) * fcap);
    if (!fb) { useq_free(nb); return false; }
    memcpy(fb, clip_.fx, sizeof(UseqFx) * clip_.fxCount);
  }
  totalNotes_ = totalNotes_ - d.count + clip_.count;
  totalFx_ = totalFx_ - d.fxCount + clip_.fxCount;
  publishNotes(d, nb, clip_.count, ncap);
  publishFx(d, fb, clip_.fxCount, fcap);
  {
    UseqLock lock;
    d.hdr = useq_keep_role(clip_.hdr, d.hdr);
  }
  return true;
}

USEQ_FLASHMEM bool UseqStore::swapPatterns(uint8_t a, uint8_t b) {
  if (!validP(a) || !validP(b) || a == b) return false;
  if (patternIsTape(a) || patternIsTape(b)) return false;   // fixed length
  PatternData& x = pat_[a];
  PatternData& y = pat_[b];
  UseqLock lock;
  UseqNote* n = x.notes; x.notes = y.notes; y.notes = n;
  UseqFx* f = x.fx;    x.fx = y.fx;       y.fx = f;
  uint16_t  t;
  t = x.count;   x.count = y.count;     y.count = t;
  t = x.cap;     x.cap = y.cap;         y.cap = t;
  t = x.fxCount; x.fxCount = y.fxCount; y.fxCount = t;
  t = x.fxCap;   x.fxCap = y.fxCap;     y.fxCap = t;
  const UseqPatternHeader h = x.hdr;
  x.hdr = useq_keep_role(y.hdr, h);
  y.hdr = useq_keep_role(h, y.hdr);
  x.version++;
  y.version++;
  return true;
}

USEQ_FLASHMEM bool UseqStore::patternInUse(uint8_t p) const {
  if (!chains_ || p >= USEQ_NUM_PATTERNS) return false;
  if (patternIsTape(p) || patternIsLive(p)) return true;
  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++)
    for (uint8_t s = 0; s < USEQ_CHAIN_SLOTS; s++)
      if (chains_[c].slot[s].pattern == p) return true;
  return false;
}

USEQ_FLASHMEM uint8_t UseqStore::findFreePattern() const {
  if (!pat_) return USEQ_NONE;
  for (uint16_t p = 0; p < USEQ_USER_PATTERNS; p++)
    if (isPatternEmpty(p) && !patternInUse(p)) return (uint8_t)p;
  return USEQ_NONE;
}

// LIVE loops and tape segments: from the top, so the SONG patterns 00..99
// stay free for the user (older projects may have them anywhere)
USEQ_FLASHMEM uint16_t UseqStore::clearSongTapeLayer(uint8_t layer, bool notes) {
  if (layer >= USEQ_NUM_LAYERS) return 0;
  uint16_t n = 0;
  for (int16_t i = (int16_t)sautoCount_ - 1; i >= 0; i--)
    if (sauto_[i].songLayer == layer + 1 && removeSongAutoAt((uint16_t)i)) n++;
  if (notes)
    for (uint8_t t = USEQ_LIVE_FIRST; t < USEQ_NUM_TRACKS; t++) {
      if (tracks_[t].mode != USEQ_TRACK_LIVE) continue;
      for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
        const uint8_t p = tapeSegment(t, sg);
        if (p != USEQ_NONE) n += removeNotes(p, 0, USEQ_MAX_STEPS - 1, (uint8_t)(1 << layer));
      }
    }
  return n;
}

USEQ_FLASHMEM uint8_t UseqStore::findFreeHiddenPattern() const {
  if (!pat_) return USEQ_NONE;
  for (int16_t p = USEQ_NUM_PATTERNS - 1; p >= USEQ_USER_PATTERNS; p--)
    if (isPatternEmpty((uint8_t)p) && !patternInUse((uint8_t)p) && !patternIsHidden((uint8_t)p)) return (uint8_t)p;
  return USEQ_NONE;
}

// ============================================================================
//  Tape tracks
// ============================================================================
bool UseqStore::patternIsTape(uint8_t p) const {
  return validP(p) && (pat_[p].hdr.flags & USEQ_PAT_TAPE);
}

bool UseqStore::patternIsLive(uint8_t p) const {
  return validP(p) && (pat_[p].hdr.flags & USEQ_PAT_LIVE);
}

USEQ_FLASHMEM uint8_t UseqStore::liveEnsurePattern(uint8_t track) {
  if (!pat_ || track >= USEQ_NUM_TRACKS) return USEQ_NONE;
  UseqTrack& trk = tracks_[track];
  if (trk.livePattern != USEQ_NONE && patternIsLive(trk.livePattern)) return trk.livePattern;
  const uint8_t p = findFreeHiddenPattern();
  if (p == USEQ_NONE) return USEQ_NONE;
  {
    UseqLock lock;
    UseqPatternHeader& h = pat_[p].hdr;
    h = UseqPatternHeader();
    uint8_t len = song_ ? song_->liveDefaultLen : 64;
    if (len < 1) len = 1;
    if (len > USEQ_MAX_STEPS) len = USEQ_MAX_STEPS;
    h.length = len;
    h.viewHint = trk.instrument == USEQ_INS_DRUM && trk.device == USEQ_DEV_INTERNAL ? USEQ_VIEW_DRUM : USEQ_VIEW_LIVE;
    h.flags = USEQ_PAT_LIVE;
    pat_[p].version++;
    trk.livePattern = p;
  }
  return p;
}

uint8_t UseqStore::tapeSegment(uint8_t track, uint8_t seg) const {
  if (!tape_ || track >= USEQ_NUM_TRACKS || seg >= USEQ_TAPE_SEGMENTS) return USEQ_NONE;
  return tape_[track][seg];
}

USEQ_FLASHMEM uint8_t UseqStore::tapeEnsureSegment(uint8_t track, uint8_t seg) {
  if (!tape_ || track >= USEQ_NUM_TRACKS || seg >= USEQ_TAPE_SEGMENTS) return USEQ_NONE;
  if (tape_[track][seg] != USEQ_NONE) return tape_[track][seg];
  const uint8_t p = findFreeHiddenPattern();
  if (p == USEQ_NONE) return USEQ_NONE;
  {
    UseqLock lock;
    UseqPatternHeader& h = pat_[p].hdr;
    h = UseqPatternHeader();
    h.length = USEQ_TAPE_SEG_STEPS;
    h.viewHint = USEQ_VIEW_LIVE;
    h.flags = USEQ_PAT_TAPE;
    pat_[p].version++;
    tape_[track][seg] = p;
  }
  return p;
}

// ---------------------------------------------------------------------------
//  Song automation
// ---------------------------------------------------------------------------
USEQ_FLASHMEM bool UseqStore::addSongAuto(uint32_t tick, uint8_t track, uint8_t layer, bool mute, uint8_t songLayer) {
  if (!sauto_ || track >= USEQ_NUM_TRACKS || layer >= USEQ_NUM_LAYERS) return false;
  if (sautoCount_ >= USEQ_SONG_AUTO_MAX) return false;
  // after all entries with the same tick (keeps the order of recording)
  uint16_t pos = sautoCount_;
  while (pos > 0 && sauto_[pos - 1].tick > tick) pos--;
  // the same track / layer at the same tick: replace
  for (uint16_t i = pos; i > 0 && sauto_[i - 1].tick == tick; i--)
    if (sauto_[i - 1].track == track && sauto_[i - 1].layer == layer) {
      sauto_[i - 1].mute = mute ? 1 : 0;
      sauto_[i - 1].songLayer = songLayer;
      sautoVersion_++;
      return true;
    }
  UseqLock lock;                                   // short: entries are 8 bytes
  memmove(&sauto_[pos + 1], &sauto_[pos], (size_t)(sautoCount_ - pos) * sizeof(UseqSongAuto));
  sauto_[pos] = { tick, track, layer, (uint8_t)(mute ? 1 : 0), (uint8_t)(songLayer <= 4 ? songLayer : 0) };
  sautoCount_ = (uint16_t)(sautoCount_ + 1);
  sautoVersion_++;
  return true;
}

USEQ_FLASHMEM uint16_t UseqStore::clearSongAutoRange(int16_t track, uint32_t fromTick, uint32_t toTick) {
  if (!sauto_) return 0;
  UseqLock lock;
  uint16_t k = 0, removed = 0;
  for (uint16_t i = 0; i < sautoCount_; i++) {
    const UseqSongAuto& a = sauto_[i];
    const bool hit = (track < 0 || a.track == track) && a.tick >= fromTick && a.tick < toTick;
    if (hit) removed++; else sauto_[k++] = a;
  }
  sautoCount_ = k;
  sautoVersion_++;
  return removed;
}

USEQ_FLASHMEM bool UseqStore::removeSongAutoAt(uint16_t index) {
  if (!sauto_ || index >= sautoCount_) return false;
  UseqLock lock;
  for (uint16_t i = index; i + 1 < sautoCount_; i++) sauto_[i] = sauto_[i + 1];
  sautoCount_--;
  sautoVersion_++;
  return true;
}

USEQ_FLASHMEM void UseqStore::swapTracks(uint8_t a, uint8_t b) {
  if (!tracks_ || a >= USEQ_NUM_TRACKS || b >= USEQ_NUM_TRACKS || a == b) return;
  UseqLock lock;
  const UseqTrack t = tracks_[a]; tracks_[a] = tracks_[b]; tracks_[b] = t;
  if (song_)
    for (uint16_t r = 0; r < USEQ_SONG_ROWS; r++) {
      const uint8_t c = song_->cell[r][a]; song_->cell[r][a] = song_->cell[r][b]; song_->cell[r][b] = c;
    }
  if (tape_)
    for (uint8_t s = 0; s < USEQ_TAPE_SEGMENTS; s++) {
      const uint8_t p = tape_[a][s]; tape_[a][s] = tape_[b][s]; tape_[b][s] = p;
    }
  if (sauto_) {
    for (uint16_t i = 0; i < sautoCount_; i++) {
      if (sauto_[i].track == a) sauto_[i].track = b;
      else if (sauto_[i].track == b) sauto_[i].track = a;
    }
    sautoVersion_++;
  }
}

USEQ_FLASHMEM void UseqStore::clearSongAuto(int16_t track) {
  if (!sauto_) return;
  UseqLock lock;
  if (track < 0) { sautoCount_ = 0; sautoVersion_++; return; }
  uint16_t k = 0;
  for (uint16_t i = 0; i < sautoCount_; i++) if (sauto_[i].track != track) sauto_[k++] = sauto_[i];
  sautoCount_ = k;
  sautoVersion_++;
}

USEQ_FLASHMEM bool UseqStore::setTapeSegment(uint8_t track, uint8_t seg, uint8_t pattern) {
  if (!tape_ || track >= USEQ_NUM_TRACKS || seg >= USEQ_TAPE_SEGMENTS) return false;
  if (pattern != USEQ_NONE && !validP(pattern)) return false;
  UseqLock lock;
  tape_[track][seg] = pattern;
  if (pattern != USEQ_NONE) {
    pat_[pattern].hdr.length = USEQ_TAPE_SEG_STEPS;
    pat_[pattern].hdr.flags |= USEQ_PAT_TAPE;
    pat_[pattern].version++;
  }
  return true;
}

uint32_t UseqStore::tapeLengthSteps(uint8_t track) const {
  if (!tape_ || track >= USEQ_NUM_TRACKS) return 0;
  for (int16_t s = USEQ_TAPE_SEGMENTS - 1; s >= 0; s--) {
    const uint8_t p = tape_[track][s];
    if (p != USEQ_NONE && !isPatternEmpty(p)) {         // up to the last event, not the segment end
      const UseqNote* n = notes(p);
      uint32_t last = 0;
      for (uint16_t i = 0; i < noteCount(p); i++) if ((uint32_t)n[i].step + 1 > last) last = n[i].step + 1u;
      return (uint32_t)s * USEQ_TAPE_SEG_STEPS + last;
    }
  }
  return 0;
}

USEQ_FLASHMEM void UseqStore::clearTape(uint8_t track) {
  if (!tape_ || track >= USEQ_NUM_TRACKS) return;
  for (uint8_t s = 0; s < USEQ_TAPE_SEGMENTS; s++) {
    const uint8_t p = tape_[track][s];
    if (p == USEQ_NONE) continue;
    {
      UseqLock lock;
      tape_[track][s] = USEQ_NONE;
    }
    clearPattern(p);
    pat_[p].hdr = UseqPatternHeader();
  }
}

// ============================================================================
//  Undo
// ============================================================================
USEQ_FLASHMEM void UseqStore::dropUndo() {
  if (!undo_.valid) return;
  // Undo buffers may have been published before (after an undo), so they
  // go through the retire queue like any other buffer.
  retire(undo_.notes);
  retire(undo_.fx);
  undo_ = UndoData();
}

USEQ_FLASHMEM bool UseqStore::snapshot(uint8_t p) {
  if (!validP(p)) return false;
  dropUndo();
  const PatternData& d = pat_[p];
  UndoData u;
  u.pattern = p;
  u.count = d.count;
  u.fxCount = d.fxCount;
  u.hdr = d.hdr;
  if (d.count) {
    u.notes = (UseqNote*)useq_malloc(sizeof(UseqNote) * d.count);
    if (!u.notes) return false;
    memcpy(u.notes, d.notes, sizeof(UseqNote) * d.count);
  }
  if (d.fxCount) {
    u.fx = (UseqFx*)useq_malloc(sizeof(UseqFx) * d.fxCount);
    if (!u.fx) { useq_free(u.notes); return false; }
    memcpy(u.fx, d.fx, sizeof(UseqFx) * d.fxCount);
  }
  u.valid = true;
  undo_ = u;
  return true;
}

USEQ_FLASHMEM bool UseqStore::undo() {
  if (!undo_.valid || !validP(undo_.pattern)) return false;
  PatternData& d = pat_[undo_.pattern];

  // The current buffers become the new undo data (no copy, no free: the
  // engine may still read them this tick, and nobody changes them later).
  UndoData redo;
  redo.valid = true;
  redo.pattern = undo_.pattern;
  redo.notes = d.notes;
  redo.fx = d.fx;
  redo.count = d.count;
  redo.fxCount = d.fxCount;
  redo.hdr = d.hdr;

  totalNotes_ = totalNotes_ - d.count + undo_.count;
  totalFx_ = totalFx_ - d.fxCount + undo_.fxCount;
  {
    UseqLock lock;
    d.notes = undo_.notes;  d.count = undo_.count;    d.cap = undo_.count;
    d.fx = undo_.fx;        d.fxCount = undo_.fxCount; d.fxCap = undo_.fxCount;
    d.hdr = undo_.hdr;
    d.version++;
  }
  undo_ = redo;
  return true;
}

// ============================================================================
//  Chains
// ============================================================================
UseqChain& UseqStore::chain(uint8_t c) {
  return chains_[c < USEQ_NUM_CHAINS ? c : 0];
}
const UseqChain& UseqStore::chain(uint8_t c) const {
  return chains_[c < USEQ_NUM_CHAINS ? c : 0];
}

uint8_t UseqStore::chainLength(uint8_t c) const {
  if (!chains_ || c >= USEQ_NUM_CHAINS) return 0;
  uint8_t n = 0;
  while (n < USEQ_CHAIN_SLOTS && chains_[c].slot[n].pattern != USEQ_NONE) n++;
  return n;
}

USEQ_FLASHMEM bool UseqStore::setChainSlot(uint8_t c, uint8_t slot, uint8_t pattern, int8_t transpose,
  uint8_t layerMask, uint8_t repeat) {
  if (!chains_ || c >= USEQ_NUM_CHAINS || slot >= USEQ_CHAIN_SLOTS) return false;
  if (pattern != USEQ_NONE && pattern >= USEQ_NUM_PATTERNS) return false;
  if (pattern != USEQ_NONE && patternIsHidden(pattern)) return false;   // LIVE / TAPE patterns stay off the grid
  if (pattern == USEQ_NONE) return clearChainSlot(c, slot);
  if (slot > chainLength(c)) return false;   // no gaps inside a chain
  if (transpose < -48) transpose = -48;
  if (transpose > 48) transpose = 48;
  UseqLock lock;
  UseqChainSlot& s = chains_[c].slot[slot];
  s.pattern = pattern;
  s.transpose = transpose;
  s.layerMask = layerMask & 0x0F;
  s.repeat = repeat > 15 ? 15 : repeat;
  return true;
}

USEQ_FLASHMEM bool UseqStore::clearChainSlot(uint8_t c, uint8_t slot) {
  if (!chains_ || c >= USEQ_NUM_CHAINS || slot >= USEQ_CHAIN_SLOTS) return false;
  UseqLock lock;
  UseqChain& ch = chains_[c];
  for (uint8_t s = slot; s + 1 < USEQ_CHAIN_SLOTS; s++) ch.slot[s] = ch.slot[s + 1];
  ch.slot[USEQ_CHAIN_SLOTS - 1] = UseqChainSlot();
  return true;
}

USEQ_FLASHMEM bool UseqStore::insertChainSlot(uint8_t c, uint8_t slot, uint8_t pattern) {
  if (!chains_ || c >= USEQ_NUM_CHAINS || slot >= USEQ_CHAIN_SLOTS) return false;
  if (pattern >= USEQ_NUM_PATTERNS) return false;
  const uint8_t n = chainLength(c);
  if (n >= USEQ_CHAIN_SLOTS || slot > n) return false;
  UseqLock lock;
  UseqChain& ch = chains_[c];
  for (uint8_t s = n; s > slot; s--) ch.slot[s] = ch.slot[s - 1];
  ch.slot[slot] = UseqChainSlot();
  ch.slot[slot].pattern = pattern;
  return true;
}

USEQ_FLASHMEM bool UseqStore::clearChain(uint8_t c) {
  if (!chains_ || c >= USEQ_NUM_CHAINS) return false;
  UseqLock lock;
  chains_[c] = UseqChain();
  return true;
}

USEQ_FLASHMEM bool UseqStore::chainInUse(uint8_t c) const {
  if (!song_ || c >= USEQ_NUM_CHAINS) return false;
  for (uint16_t r = 0; r < USEQ_SONG_ROWS; r++)
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
      if (song_->cell[r][t] == c) return true;
  return false;
}

USEQ_FLASHMEM uint8_t UseqStore::findFreeChain() const {
  if (!chains_) return USEQ_NONE;
  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++)
    if (chainLength(c) == 0 && !chainInUse(c)) return (uint8_t)c;
  return USEQ_NONE;
}

// ============================================================================
//  Song
// ============================================================================
uint8_t UseqStore::songCell(uint8_t row, uint8_t track) const {
  if (!song_ || row >= USEQ_SONG_ROWS || track >= USEQ_NUM_TRACKS) return USEQ_NONE;
  return song_->cell[row][track];
}

USEQ_FLASHMEM bool UseqStore::setSongCell(uint8_t row, uint8_t track, uint8_t chainId) {
  if (!song_ || row >= USEQ_SONG_ROWS || track >= USEQ_NUM_TRACKS) return false;
  if (chainId != USEQ_NONE && track >= USEQ_SONG_TRACKS) return false;   // the LIVE part has no song grid
  if (chainId != USEQ_NONE && chainId >= USEQ_NUM_CHAINS) return false;
  song_->cell[row][track] = chainId;
  return true;
}

USEQ_FLASHMEM uint16_t UseqStore::songLength() const {
  if (!song_) return 0;
  for (int16_t r = USEQ_SONG_ROWS - 1; r >= 0; r--)
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
      if (song_->cell[r][t] != USEQ_NONE) return (uint16_t)r + 1;
  return 0;
}

USEQ_FLASHMEM bool UseqStore::insertSongRow(uint8_t row) {
  if (!song_ || row >= USEQ_SONG_ROWS) return false;
  UseqLock lock;
  memmove(&song_->cell[row + 1][0], &song_->cell[row][0],
    (size_t)(USEQ_SONG_ROWS - 1 - row) * USEQ_NUM_TRACKS);
  memset(&song_->cell[row][0], USEQ_NONE, USEQ_NUM_TRACKS);
  return true;
}

USEQ_FLASHMEM bool UseqStore::deleteSongRow(uint8_t row) {
  if (!song_ || row >= USEQ_SONG_ROWS) return false;
  UseqLock lock;
  memmove(&song_->cell[row][0], &song_->cell[row + 1][0],
    (size_t)(USEQ_SONG_ROWS - 1 - row) * USEQ_NUM_TRACKS);
  memset(&song_->cell[USEQ_SONG_ROWS - 1][0], USEQ_NONE, USEQ_NUM_TRACKS);
  return true;
}

USEQ_FLASHMEM bool UseqStore::clearSongRow(uint8_t row) {
  if (!song_ || row >= USEQ_SONG_ROWS) return false;
  memset(&song_->cell[row][0], USEQ_NONE, USEQ_NUM_TRACKS);
  return true;
}

USEQ_FLASHMEM void UseqStore::clearSong() {
  if (!song_) return;
  memset(song_->cell, USEQ_NONE, sizeof(song_->cell));
  song_->loopStart = USEQ_NONE;
  song_->loopEnd = USEQ_NONE;
  for (auto& part : song_->parts) part = UseqSongPart();
  song_->arranger = 0;
  song_->partSwitch = USEQ_PARTSW_PART_END;
  song_->chordZoneLo = 0;
  song_->chordZoneHi = 0;
  song_->songZoneLo = 48;
  song_->songZoneOn = 0;
  song_->chordAutostart = 0;
  song_->tapeMute = 0;
  song_->tapeRec = 0xFF;
  useq_tape_cfg_reset();                                // TAPE1-4: DX1-DX4
  song_->gridMode = 0;
  song_->gridBars = 0;                                  // AUTO
  song_->gridStart = song_->gridEnd = 0;
  song_->gridLoop = 1;
  memset(song_->grid, 0, sizeof(song_->grid));
}
