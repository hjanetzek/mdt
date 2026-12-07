// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_tools.cpp : pattern operations used by the editors
// ============================================================================
#include "sequencer/unified_seq_config.h"


#include "sequencer/unified_seq_tools.h"
#include <stdio.h>
#include "sequencer/unified_seq_engine.h"   // chord intervals

const uint16_t useq_scale_mask[USEQ_SCALE_COUNT] = {
  0xAB5,   // major        1 0 1 0 1 1 0 1 0 1 0 1
  0x5AD,   // minor        1 0 1 1 0 1 0 1 1 0 1 0
  0x6AD,   // dorian
  0x5AB,   // phrygian
  0xAD5,   // lydian
  0x6B5,   // mixolydian
  0x56B,   // locrian
  0x9AD,   // harmonic minor
  0xAAD,   // melodic minor
  0x295,   // pentatonic major
  0x4A9,   // pentatonic minor
  0x4E9,   // blues
  0xFFF    // chromatic
};

const char useq_scale_names[USEQ_SCALE_COUNT][10] = {
  "MAJOR", "MINOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYD.", "LOCRIAN",
  "HARM.MIN", "MEL.MIN", "PENTA MAJ", "PENTA MIN", "BLUES", "CHROMATIC"
};

// ---------------------------------------------------------------------------
//  Helpers: work on a private copy, then replace in one swap
// ---------------------------------------------------------------------------
namespace {

  struct NoteCopy {
    UseqNote* n = nullptr;
    uint16_t  count = 0;
    USEQ_FLASHMEM bool load(const UseqStore& st, uint8_t p, uint16_t extra = 0) {
      count = st.noteCount(p);
      const uint32_t total = (uint32_t)count + extra;
      if (total == 0) return true;
      n = (UseqNote*)useq_malloc(sizeof(UseqNote) * total);
      if (!n) return false;
      if (count) memcpy(n, st.notes(p), sizeof(UseqNote) * count);
      return true;
    }
    ~NoteCopy() { useq_free(n); }
  };

  struct FxCopy {
    UseqFx* f = nullptr;
    uint16_t count = 0;
    USEQ_FLASHMEM bool load(const UseqStore& st, uint8_t p, uint16_t extra = 0) {
      count = st.fxCount(p);
      const uint32_t total = (uint32_t)count + extra;
      if (total == 0) return true;
      f = (UseqFx*)useq_malloc(sizeof(UseqFx) * total);
      if (!f) return false;
      if (count) memcpy(f, st.fx(p), sizeof(UseqFx) * count);
      return true;
    }
    ~FxCopy() { useq_free(f); }
  };

  USEQ_FLASHMEM inline bool inLayers(const UseqNote& n, uint8_t mask) { return (mask >> n.layer()) & 1; }

  USEQ_FLASHMEM inline bool hasPitch(uint8_t kind) {
    return kind == USEQ_KIND_NOTE || kind == USEQ_KIND_CHORD || kind == USEQ_KIND_PITCHED_DRUM ||
      kind == USEQ_KIND_POLY_PRESSURE;
  }

  USEQ_FLASHMEM uint8_t patLen(const UseqStore& st, uint8_t p) {
    uint8_t l = st.header(p).length;
    return (l < 1) ? 1 : (l > USEQ_MAX_STEPS ? USEQ_MAX_STEPS : l);
  }

  USEQ_FLASHMEM uint32_t rnd(uint32_t& s) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
  }

}  // namespace

// ============================================================================
USEQ_FLASHMEM int32_t useq_tool_transpose(UseqStore& st, uint8_t p, int8_t semis, uint8_t layerMask) {
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  const bool sdrum = st.header(p).viewHint == USEQ_VIEW_SDRUM;   // a synth drum note is a kit key, not a pitch
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    if (!inLayers(n, layerMask) || !hasPitch(n.kind())) continue;
    if (sdrum && n.kind() == USEQ_KIND_NOTE) continue;
    int16_t v = (int16_t)n.note + semis;
    if (v < 0) v = 0;
    if (v > 127) v = 127;
    if (v != n.note) { n.note = (uint8_t)v; changed++; }
  }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, c.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_quantize(UseqStore& st, uint8_t p, uint8_t gridTicks, uint8_t strength, uint8_t layerMask) {
  if (gridTicks == 0) return 0;
  if (strength > 100) strength = 100;
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  const int32_t total = (int32_t)patLen(st, p) * USEQ_TICKS_PER_STEP;
  int32_t changed = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    if (!inLayers(n, layerMask) || !useq_kind_is_note(n.kind())) continue;
    const int32_t t = (int32_t)n.step * USEQ_TICKS_PER_STEP + n.tick;
    if (t >= total) continue;
    const int32_t q = ((t + gridTicks / 2) / gridTicks) * gridTicks;
    int32_t nt = t + (q - t) * strength / 100;
    if (nt >= total) nt -= total;              // rounded onto the pattern end: wrap
    if (nt == t) continue;
    n.step = (uint8_t)(nt / USEQ_TICKS_PER_STEP);
    n.tick = (uint8_t)(nt % USEQ_TICKS_PER_STEP);
    changed++;
  }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, c.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_scale_quantize(UseqStore& st, uint8_t p, uint8_t root, uint8_t scale, uint8_t layerMask) {
  if (scale >= USEQ_SCALE_COUNT) return USEQ_ERR_RANGE;
  const uint16_t mask = useq_scale_mask[scale];
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  const bool sdrum = st.header(p).viewHint == USEQ_VIEW_SDRUM;   // kit keys: nothing to quantize
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    const uint8_t k = n.kind();
    if (!inLayers(n, layerMask) || (k != USEQ_KIND_NOTE && k != USEQ_KIND_CHORD)) continue;
    if (sdrum && k == USEQ_KIND_NOTE) continue;
    auto inScale = [&](int16_t note) { return (mask >> (((note - root) % 12 + 12) % 12)) & 1; };
    if (inScale(n.note)) continue;
    int16_t best = n.note;
    for (int16_t d = 1; d <= 6; d++) {
      if (n.note - d >= 0 && inScale(n.note - d)) { best = n.note - d; break; }
      if (n.note + d <= 127 && inScale(n.note + d)) { best = n.note + d; break; }
    }
    if (best != n.note) { n.note = (uint8_t)best; changed++; }
  }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, c.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_rotate(UseqStore& st, uint8_t p, int16_t steps, uint8_t layerMask) {
  const int16_t len = patLen(st, p);
  int16_t sh = steps % len;
  if (sh < 0) sh += len;
  if (sh == 0) return 0;
  NoteCopy c;
  FxCopy f;
  if (!c.load(st, p) || !f.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    if (n.step >= len || !inLayers(n, layerMask)) continue;
    n.step = (uint8_t)((n.step + sh) % len);
    changed++;
  }
  if (layerMask == 0x0F)
    for (uint16_t i = 0; i < f.count; i++)
      if (f.f[i].step < len) { f.f[i].step = (uint8_t)((f.f[i].step + sh) % len); changed++; }
  int32_t r = st.replaceNotes(p, c.n, c.count);
  if (r < 0) return r;
  if (layerMask == 0x0F) {
    r = st.replaceFx(p, f.f, f.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_reverse(UseqStore& st, uint8_t p, uint8_t layerMask) {
  const uint8_t len = patLen(st, p);
  NoteCopy c;
  FxCopy f;
  if (!c.load(st, p) || !f.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    if (n.step >= len || !inLayers(n, layerMask)) continue;
    n.step = (uint8_t)(len - 1 - n.step);
    changed++;
  }
  if (layerMask == 0x0F)
    for (uint16_t i = 0; i < f.count; i++)
      if (f.f[i].step < len) { f.f[i].step = (uint8_t)(len - 1 - f.f[i].step); changed++; }
  int32_t r = st.replaceNotes(p, c.n, c.count);
  if (r < 0) return r;
  if (layerMask == 0x0F) {
    r = st.replaceFx(p, f.f, f.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_double(UseqStore& st, uint8_t p) {
  const uint8_t len = patLen(st, p);
  if ((uint16_t)len * 2 > USEQ_MAX_STEPS || st.patternIsTape(p)) return USEQ_ERR_RANGE;
  NoteCopy c;
  FxCopy f;
  if (!c.load(st, p, st.noteCount(p)) || !f.load(st, p, st.fxCount(p))) return USEQ_ERR_NOMEM;
  uint16_t nc = c.count, fc = f.count;
  for (uint16_t i = 0; i < c.count; i++)
    if (c.n[i].step < len) { c.n[nc] = c.n[i]; c.n[nc].step += len; nc++; }
  for (uint16_t i = 0; i < f.count; i++)
    if (f.f[i].step < len) { f.f[fc] = f.f[i]; f.f[fc].step += len; fc++; }
  // anything beyond the old length would collide: drop it
  uint16_t keep = 0;
  for (uint16_t i = 0; i < nc; i++)
    if (!(i < c.count && c.n[i].step >= len)) c.n[keep++] = c.n[i];
  int32_t r = st.replaceNotes(p, c.n, keep);
  if (r < 0) return r;
  uint16_t fkeep = 0;
  for (uint16_t i = 0; i < fc; i++)
    if (!(i < f.count && f.f[i].step >= len)) f.f[fkeep++] = f.f[i];
  r = st.replaceFx(p, f.f, fkeep);
  if (r < 0) return r;
  st.setLength(p, len * 2);
  return keep;
}

USEQ_FLASHMEM int32_t useq_tool_fill(UseqStore& st, uint8_t p, const UseqNote& proto, uint8_t every, uint8_t offset) {
  if (every == 0) return USEQ_ERR_RANGE;
  const uint8_t len = patLen(st, p);
  const uint16_t add = (uint16_t)((len + every - 1) / every);
  NoteCopy c;
  if (!c.load(st, p, add)) return USEQ_ERR_NOMEM;
  uint16_t nc = c.count;
  int32_t added = 0;
  for (uint16_t s = offset; s < len; s += every) {
    UseqNote n = proto;
    n.step = (uint8_t)s;
    n.tick = 0;
    c.n[nc++] = n;
    added++;
  }
  const int32_t r = st.replaceNotes(p, c.n, nc);
  return r < 0 ? r : added;
}

USEQ_FLASHMEM int32_t useq_tool_humanize(UseqStore& st, uint8_t p, uint8_t timingTicks, uint8_t velAmount,
  uint8_t layerMask, uint32_t seed) {
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  uint32_t s = seed ? seed : 0x9E3779B9u;
  int32_t changed = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    if (!inLayers(n, layerMask) || !useq_kind_is_note(n.kind())) continue;
    if (timingTicks) {
      int16_t t = (int16_t)n.tick + (int16_t)(rnd(s) % (timingTicks + 1));
      if (t > USEQ_TICKS_PER_STEP - 1) t = USEQ_TICKS_PER_STEP - 1;
      n.tick = (uint8_t)t;
    }
    if (velAmount) {
      int16_t v = (int16_t)n.vel + (int16_t)(rnd(s) % (2u * velAmount + 1)) - velAmount;
      if (v < 1) v = 1;
      if (v > 127) v = 127;
      n.vel = (uint8_t)v;
    }
    changed++;
  }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, c.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_set_length(UseqStore& st, uint8_t p, uint16_t ticks, uint8_t layerMask) {
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote& n = c.n[i];
    if (!inLayers(n, layerMask) || !useq_kind_is_note(n.kind())) continue;
    n.len = ticks;
    changed++;
  }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, c.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_clear_kinds(UseqStore& st, uint8_t p, uint8_t kindMask, uint8_t layerMask) {
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  uint16_t keep = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    const UseqNote& n = c.n[i];
    if (inLayers(n, layerMask) && ((kindMask >> n.kind()) & 1)) continue;
    c.n[keep++] = n;
  }
  const int32_t removed = c.count - keep;
  if (removed) {
    const int32_t r = st.replaceNotes(p, c.n, keep);
    if (r < 0) return r;
  }
  return removed;
}

USEQ_FLASHMEM int32_t useq_tool_move_layer(UseqStore& st, uint8_t p, uint8_t fromLayer, uint8_t toLayer) {
  if (fromLayer >= USEQ_NUM_LAYERS || toLayer >= USEQ_NUM_LAYERS || fromLayer == toLayer) return 0;
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  for (uint16_t i = 0; i < c.count; i++)
    if (c.n[i].layer() == fromLayer) { c.n[i].setLayer(toLayer); changed++; }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, c.count);
    if (r < 0) return r;
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_remove_layer(UseqStore& st, uint8_t p, uint8_t layer, bool merge) {
  if (layer >= USEQ_NUM_LAYERS || (merge && layer == 0)) return 0;
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  int32_t changed = 0;
  uint16_t keep = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    UseqNote n = c.n[i];
    const uint8_t l = n.layer();
    if (l == layer) {
      changed++;
      if (!merge) continue;                       // delete
      n.setLayer((uint8_t)(l - 1));               // merge into the layer below
    }
    else if (l > layer) {
      n.setLayer((uint8_t)(l - 1));               // upper layers move down
      changed++;
    }
    c.n[keep++] = n;
  }
  if (changed) {
    const int32_t r = st.replaceNotes(p, c.n, keep);
    if (r < 0) return r;
    if (merge) useq_tool_remove_duplicates(st, p, (uint8_t)(1 << (layer - 1)));   // merged layers: no double notes
  }
  return changed;
}

USEQ_FLASHMEM int32_t useq_tool_remove_duplicates(UseqStore& st, uint8_t p, uint8_t layerMask, uint8_t windowTicks) {
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  bool* drop = (bool*)useq_malloc(c.count ? c.count : 1);
  if (!drop) return USEQ_ERR_NOMEM;
  memset(drop, 0, c.count ? c.count : 1);
  int32_t removed = 0;
  for (uint16_t i = 0; i < c.count; i++) {              // sorted by step / tick
    if (drop[i]) continue;
    UseqNote& a = c.n[i];
    if (a.kind() != USEQ_KIND_NOTE || !((layerMask >> a.layer()) & 1)) continue;
    const int32_t ta = (int32_t)a.step * USEQ_TICKS_PER_STEP + a.tick;
    for (uint16_t j = i + 1; j < c.count; j++) {
      const UseqNote& b = c.n[j];
      const int32_t tb = (int32_t)b.step * USEQ_TICKS_PER_STEP + b.tick;
      if (tb - ta > windowTicks) break;
      if (drop[j] || b.kind() != USEQ_KIND_NOTE || b.note != a.note || b.layer() != a.layer()) continue;
      if (b.vel > a.vel) a.vel = b.vel;
      const int32_t end = (ta + (int32_t)a.len > tb + (int32_t)b.len) ? ta + (int32_t)a.len : tb + (int32_t)b.len;
      a.len = (uint16_t)((end - ta) > 32000 ? 32000 : (end - ta));
      drop[j] = true;
      removed++;
    }
  }
  if (removed) {
    uint16_t k = 0;
    for (uint16_t i = 0; i < c.count; i++) if (!drop[i]) c.n[k++] = c.n[i];
    const int32_t r = st.replaceNotes(p, c.n, k);
    if (r < 0) { useq_free(drop); return r; }
  }
  useq_free(drop);
  return removed;
}

USEQ_FLASHMEM int32_t useq_tool_bounce(UseqStore& st, uint8_t src, uint8_t dst, uint8_t layerMask) {
  if (src == dst || !st.copyPattern(src, dst)) return USEQ_ERR_RANGE;
  st.header(dst).flags = 0;                               // a normal SONG pattern
  if (st.header(dst).viewHint == USEQ_VIEW_LIVE) st.header(dst).viewHint = USEQ_VIEW_INST;
  st.touch(dst);
  NoteCopy c;
  if (!c.load(st, dst)) return USEQ_ERR_NOMEM;
  uint16_t k = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    if (!((layerMask >> c.n[i].layer()) & 1)) continue;   // muted layers stay out
    UseqNote n = c.n[i];
    n.setLayer(0);
    c.n[k++] = n;
  }
  const int32_t r = st.replaceNotes(dst, c.n, k);         // same note on two layers: the louder one
  if (r < 0) return r;
  useq_tool_remove_duplicates(st, dst, 0x01, 3);
  return st.noteCount(dst);
}

USEQ_FLASHMEM int32_t useq_tool_load_into_layer(UseqStore& st, uint8_t src, uint8_t dst, uint8_t layer) {
  if (src == dst || layer >= USEQ_NUM_LAYERS) return USEQ_ERR_RANGE;
  NoteCopy a, b;
  if (!a.load(st, dst) || !b.load(st, src)) return USEQ_ERR_NOMEM;
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * ((uint32_t)a.count + b.count + 1));
  if (!buf) return USEQ_ERR_NOMEM;
  uint32_t k = 0;
  for (uint16_t i = 0; i < a.count; i++) if (a.n[i].layer() != layer) buf[k++] = a.n[i];   // other layers stay
  for (uint16_t i = 0; i < b.count; i++) { UseqNote n = b.n[i]; n.setLayer(layer); buf[k++] = n; }
  const int32_t r = st.replaceNotes(dst, buf, (uint16_t)k);
  useq_free(buf);
  if (r < 0) return r;
  st.setLength(dst, st.header(src).length);
  return b.count;
}

USEQ_FLASHMEM uint8_t useq_layer_mutes_after_remove(uint8_t mutes, uint8_t layer) {
  const uint8_t lowMask = (uint8_t)((1 << layer) - 1);          // as livesequencer.cpp trackLayerAction
  return (uint8_t)((mutes & lowMask) | ((mutes >> 1) & (uint8_t)~lowMask));
}

USEQ_FLASHMEM int32_t useq_tool_thin_controllers(UseqStore& st, uint8_t p, uint8_t layerMask) {
  NoteCopy c;
  if (!c.load(st, p)) return USEQ_ERR_NOMEM;
  // last value per (kind, controller, layer); 0xFFFF = none yet
  typedef uint16_t LastTable[128][USEQ_NUM_LAYERS];
  LastTable* last = (LastTable*)useq_malloc(sizeof(LastTable) * 3);
  if (!last) return USEQ_ERR_NOMEM;
  memset(last, 0xFF, sizeof(LastTable) * 3);
  uint16_t keep = 0;
  for (uint16_t i = 0; i < c.count; i++) {
    const UseqNote& n = c.n[i];
    const uint8_t k = n.kind();
    int8_t slot = -1;
    if (k == USEQ_KIND_CC) slot = 0;
    else if (k == USEQ_KIND_PITCHBEND) slot = 1;
    else if (k == USEQ_KIND_CHAN_PRESSURE) slot = 2;
    if (slot >= 0 && inLayers(n, layerMask)) {
      const uint8_t ctl = (k == USEQ_KIND_CC) ? n.note : 0;
      const uint16_t v = (k == USEQ_KIND_PITCHBEND) ? (uint16_t)((n.vel << 7) | n.aux) : n.vel;
      uint16_t& l = last[slot][ctl][n.layer()];
      if (l == v) continue;
      l = v;
    }
    c.n[keep++] = n;
  }
  useq_free(last);
  const int32_t removed = c.count - keep;
  if (removed) {
    const int32_t r = st.replaceNotes(p, c.n, keep);
    if (r < 0) return r;
  }
  return removed;
}

// ============================================================================
//  Generate
// ============================================================================
const char useq_gen_style_names[USEQ_GEN_COUNT][8] = { "BASS", "MELODY", "ARP", "CHORDS" };

USEQ_FLASHMEM int32_t useq_tool_generate(UseqStore& st, uint8_t p, uint8_t root, uint8_t scale, uint8_t octave,
  uint8_t style, uint8_t density, uint32_t seed, uint8_t layer) {
  if (scale >= USEQ_SCALE_COUNT || style >= USEQ_GEN_COUNT || layer >= USEQ_NUM_LAYERS) return USEQ_ERR_RANGE;
  if (st.header(p).viewHint == USEQ_VIEW_SDRUM) return USEQ_ERR_RANGE;   // its notes are kit keys, not a melody
  if (density < 1) density = 1;
  if (density > 5) density = 5;
  if (octave > 8) octave = 8;
  // scale degrees as semitones
  int8_t deg[12];
  uint8_t nd = 0;
  for (uint8_t i = 0; i < 12; i++) if ((useq_scale_mask[scale] >> i) & 1) deg[nd++] = (int8_t)i;
  if (!nd) return USEQ_ERR_RANGE;
  const int16_t base = (int16_t)(octave + 1) * 12 + (root % 12);
  auto pitchOf = [&](int16_t d) {                    // scale degree (may be negative or > nd) -> note
    int16_t o = d >= 0 ? d / nd : -((-d + nd - 1) / nd);
    int16_t i = d - o * nd;
    int16_t n = base + o * 12 + deg[i];
    return (uint8_t)(n < 0 ? 0 : (n > 127 ? 127 : n));
    };

  NoteCopy c;
  const uint8_t len = patLen(st, p);
  if (!c.load(st, p, (uint16_t)len * 4)) return USEQ_ERR_NOMEM;
  // keep the other layers
  uint16_t keep = 0;
  for (uint16_t i = 0; i < c.count; i++) if (c.n[i].layer() != layer) c.n[keep++] = c.n[i];
  uint16_t nc = keep;
  uint32_t s = seed ? seed : 0x2545F491u;
  const uint32_t hitPct = 15 + density * 15;           // 30 .. 90 %
  int16_t walk = 0;
  int32_t added = 0;
  auto add = [&](uint8_t step, uint8_t note, uint8_t vel, uint16_t lenTicks, UseqNoteKind kind = USEQ_KIND_NOTE, uint8_t aux = 0) {
    c.n[nc++] = useq_make_note(step, 0, note, vel, lenTicks, layer, kind, aux);
    added++;
    };
  for (uint8_t st8 = 0; st8 < len; st8++) {
    const bool down = (st8 % 4) == 0;
    const uint32_t roll = rnd(s) % 100;
    const uint8_t vel = (uint8_t)(down ? 100 + rnd(s) % 20 : 70 + rnd(s) % 30);
    switch (style) {
    case USEQ_GEN_BASS: {
      if (!(down ? roll < hitPct + 30 : roll < hitPct / 2)) break;
      static const int8_t moves[8] = { 0, 0, 0, 4, 7, 0, -3, 2 };   // root heavy, fifth, octave
      const int16_t d = down && st8 % 16 == 0 ? 0 : moves[rnd(s) % 8];
      uint8_t n = pitchOf(d);
      if ((rnd(s) % 5) == 0) n = (uint8_t)(n + 12 > 127 ? n : n + 12);
      add(st8, n, vel, (uint16_t)(USEQ_TICKS_PER_STEP * (1 + rnd(s) % 2)));
      break;
    }
    case USEQ_GEN_MELODY: {
      if (!(down ? roll < hitPct + 15 : roll < hitPct)) break;
      const int16_t stepTo = (int16_t)(rnd(s) % 5) - 2;               // -2 .. +2 degrees
      walk += stepTo == 0 ? 1 : stepTo;
      if (walk > nd + 3) walk -= 4;
      if (walk < -2) walk += 3;
      add(st8, pitchOf(walk), vel, (uint16_t)(USEQ_TICKS_PER_STEP * (1 + rnd(s) % 3)));
      break;
    }
    case USEQ_GEN_ARP: {
      const uint8_t every = (uint8_t)(6 - density);                   // 5 .. 1 steps
      if (st8 % (every ? every : 1)) break;
      static const int8_t tones[4] = { 0, 2, 4, 7 };                  // root, third, fifth, octave
      const uint8_t k = (uint8_t)((st8 / (every ? every : 1)) % 4);
      add(st8, pitchOf(tones[k]), vel, (uint16_t)(USEQ_TICKS_PER_STEP * (every ? every : 1)));
      break;
    }
    default: {                                                         // chords
      const uint8_t every = (uint8_t)(density >= 4 ? 4 : (density >= 2 ? 8 : 16));
      if (st8 % every) break;
      static const int8_t prog[4] = { 0, 5, 3, 4 };                   // I vi IV V as scale degrees
      const int16_t d = prog[(st8 / every) % 4];
      const int16_t third = deg[(d + 2) % nd] - deg[d % nd];
      const uint8_t type = ((third + 12) % 12) == 3 ? USEQ_CHORD_MINOR : USEQ_CHORD_MAJOR;
      add(st8, pitchOf(d), vel, (uint16_t)(USEQ_TICKS_PER_STEP * every - 2), USEQ_KIND_CHORD, useq_chord_aux(type, 3));
      break;
    }
    }
  }
  const int32_t r = st.replaceNotes(p, c.n, nc);
  return r < 0 ? r : added;
}

// ============================================================================
//  Chord Arranger: detection and harmonizing
// ============================================================================
// Port of arranger.cpp (detectChordType / updateCurrentChord), including its
// way of choosing the chord tones, so imported songs sound as before.
static bool hasIv(const uint8_t* iv, uint8_t n, uint8_t x) {
  for (uint8_t i = 0; i < n; i++) if (iv[i] == x) return true;
  return false;
}

USEQ_FLASHMEM static const char* detectType(const uint8_t* iv, uint8_t n) {
  if (n < 3) return nullptr;
  const bool m3 = hasIv(iv, n, 3), M3 = hasIv(iv, n, 4), d5 = hasIv(iv, n, 6), P5 = hasIv(iv, n, 7);
  const bool a5 = hasIv(iv, n, 8), m7 = hasIv(iv, n, 10), M6 = hasIv(iv, n, 9), M7 = hasIv(iv, n, 11);
  if (n >= 4) {
    if (M3 && P5 && m7) return PSTR("7th");
    if (M3 && P5 && M7) return PSTR("Maj7");
    if (m3 && P5 && m7) return PSTR("m7");
    if (m3 && P5 && M7) return PSTR("mMaj7");
    if (m3 && d5 && hasIv(iv, n, 9)) return PSTR("dim7");
    if (m3 && d5 && m7) return PSTR("m7b5");
    if (M3 && a5 && m7) return PSTR("aug7");
    if (M3 && P5 && M6) return "6";
    if (m3 && P5 && M6) return PSTR("m6");
  }
  if (M3 && P5) return PSTR("Major");
  if (m3 && P5) return PSTR("Minor");
  if (m3 && d5) return PSTR("Diminished");
  if (M3 && a5) return PSTR("Augmented");
  return nullptr;
}

USEQ_FLASHMEM bool useq_detect_chord(const uint8_t* notes, uint8_t n, UseqChordInfo& c, const char** typeName) {
  c = UseqChordInfo();
  if (typeName) *typeName = nullptr;
  if (n < 3) return false;
  if (n > 16) n = 16;
  uint8_t pc[16], iv[16];
  for (uint8_t i = 0; i < n; i++) pc[i] = notes[i] % 12;
  for (uint8_t i = 1; i < n; i++) {                   // sort the pitch classes
    const uint8_t v = pc[i];
    uint8_t j = i;
    while (j > 0 && pc[j - 1] > v) { pc[j] = pc[j - 1]; j--; }
    pc[j] = v;
  }
  const char* type = nullptr;
  uint8_t root = 0;
  bool hasSeventh = false;
  for (uint8_t i = 0; i < n && !type; i++) {          // each note as the root, lowest first
    root = pc[i];
    for (uint8_t k = 0; k < n; k++) iv[k] = (uint8_t)((pc[k] - root + 12) % 12);
    type = detectType(iv, n);
    if (type) hasSeventh = strstr(type, "7") != nullptr || n >= 4;
  }
  if (!type && n == 3) { root = pc[0]; type = PSTR("Major"); hasSeventh = false; }
  if (!type) return false;
  c.active = 1;
  c.root = root;
  c.hasSeventh = hasSeventh;
  // the tones as the original chooses them (its "m" test also matches
  // "Diminished" and "Augmented")
  if (strstr(type, PSTR("Major")) || strstr(type, "6")) {
    c.third = (root + 4) % 12; c.fifth = (root + 7) % 12;
    if (strstr(type, PSTR("Maj7"))) { c.seventh = (root + 11) % 12; c.hasSeventh = 1; }
  }
  else if (strstr(type, PSTR("Minor")) || strstr(type, "m")) {
    c.third = (root + 3) % 12; c.fifth = (root + 7) % 12;
    if (strstr(type, PSTR("mMaj7"))) { c.seventh = (root + 11) % 12; c.hasSeventh = 1; }
    else if (strstr(type, PSTR("m7"))) { c.seventh = (root + 10) % 12; c.hasSeventh = 1; }
  }
  else if (strstr(type, PSTR("Diminished"))) {
    c.third = (root + 3) % 12; c.fifth = (root + 6) % 12;
  }
  else if (strstr(type, PSTR("Augmented"))) {
    c.third = (root + 4) % 12; c.fifth = (root + 8) % 12;
  }
  else if (strstr(type, "7")) {
    c.third = (root + 4) % 12; c.fifth = (root + 7) % 12; c.seventh = (root + 10) % 12; c.hasSeventh = 1;
  }
  if (typeName) *typeName = type;
  return true;
}

USEQ_FLASHMEM void useq_chord_name(uint8_t root, const char* typeName, char* out) {
  static const char* const nn[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  sprintf(out, PSTR("%s %s"), nn[root % 12], typeName ? typeName : "");
}

// ============================================================================
//  Smart Filter
// ============================================================================
USEQ_FLASHMEM static bool patternHasDrum(const UseqStore& st, uint8_t p, uint8_t sample, uint8_t midinote) {
  const UseqNote* n = st.notes(p);
  const bool sdrum = st.header(p).viewHint == USEQ_VIEW_SDRUM;   // synth drum keys are no samples
  for (uint16_t i = 0; i < st.noteCount(p); i++) {
    if (!sdrum && n[i].kind() == USEQ_KIND_NOTE && n[i].note == midinote) return true;
    if (n[i].kind() == USEQ_KIND_PITCHED_DRUM && n[i].aux == sample) return true;
  }
  return false;
}

USEQ_FLASHMEM bool useq_drum_sample_in_use(const UseqStore& st, uint8_t sample, uint8_t midinote) {
  if (!st.isReady()) return false;
  // pitched drums can sit on any track; drum notes count on drum patterns and drum tracks
  bool checked[USEQ_NUM_PATTERNS] = { false };
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    const bool drumTrack = useq_dest_is_drum(useq_track_dest(st.track(t)));
    if (!drumTrack) continue;
    for (uint8_t s = 0; s < USEQ_TAPE_SEGMENTS; s++) {
      const uint8_t p = st.tapeSegment(t, s);
      if (p != USEQ_NONE && !checked[p]) { checked[p] = true; if (patternHasDrum(st, p, sample, midinote)) return true; }
    }
    for (uint16_t r = 0; r < USEQ_SONG_ROWS; r++) {
      const uint8_t c = st.songCell((uint8_t)r, t);
      if (c == USEQ_NONE) continue;
      for (uint8_t k = 0; k < st.chainLength(c); k++) {
        const uint8_t p = st.chain(c).slot[k].pattern;
        if (!checked[p]) { checked[p] = true; if (patternHasDrum(st, p, sample, midinote)) return true; }
      }
    }
  }
  for (uint16_t p = 0; p < USEQ_NUM_PATTERNS; p++) {   // drum patterns not placed yet, pitched drums anywhere
    if (checked[p] || st.isPatternEmpty((uint8_t)p)) continue;
    const UseqNote* n = st.notes((uint8_t)p);
    const bool drumPat = st.header((uint8_t)p).viewHint == USEQ_VIEW_DRUM;
    for (uint16_t i = 0; i < st.noteCount((uint8_t)p); i++) {
      if (n[i].kind() == USEQ_KIND_PITCHED_DRUM && n[i].aux == sample) return true;
      if (drumPat && n[i].kind() == USEQ_KIND_NOTE && n[i].note == midinote) return true;
    }
  }
  return false;
}

// ============================================================================
//  Analysis
// ============================================================================
USEQ_FLASHMEM bool useq_detect_key(const UseqStore& st, uint8_t p, uint8_t& root, uint8_t& scale) {
  // Krumhansl-Kessler key profiles
  static const float majorP[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
  static const float minorP[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
  float hist[12] = { 0 };
  float total = 0;
  if (st.header(p).viewHint == USEQ_VIEW_SDRUM) return false;   // kit keys: no key
  const UseqNote* n = st.notes(p);
  for (uint16_t i = 0; i < st.noteCount(p); i++) {
    const uint8_t k = n[i].kind();
    const float w = (float)(n[i].len ? n[i].len : USEQ_TICKS_PER_STEP);
    if (k == USEQ_KIND_NOTE) {
      hist[n[i].note % 12] += w;
      total += w;
    }
    else if (k == USEQ_KIND_CHORD) {
      const uint8_t type = useq_chord_type(n[i].aux) % USEQ_CHORD_COUNT;
      const uint8_t cnt = useq_chord_count(n[i].aux);
      for (uint8_t j = 0; j < cnt; j++) {
        hist[(n[i].note + useq_chord_intervals[type][j]) % 12] += w;
        total += w;
      }
    }
  }
  if (total <= 0) return false;
  float best = -1e9f;
  for (uint8_t r = 0; r < 12; r++) {
    for (uint8_t m = 0; m < 2; m++) {
      const float* prof = m ? minorP : majorP;
      float score = 0;
      for (uint8_t i = 0; i < 12; i++) score += hist[(r + i) % 12] * prof[i];
      if (score > best) {
        best = score;
        root = r;
        scale = m ? USEQ_SCALE_MINOR : USEQ_SCALE_MAJOR;
      }
    }
  }
  return true;
}

USEQ_FLASHMEM bool useq_pitch_range(const UseqStore& st, uint8_t p, uint8_t& lo, uint8_t& hi) {
  lo = 127;
  hi = 0;
  bool any = false;
  const UseqNote* n = st.notes(p);
  for (uint16_t i = 0; i < st.noteCount(p); i++) {
    const uint8_t k = n[i].kind();
    if (k != USEQ_KIND_NOTE && k != USEQ_KIND_CHORD && k != USEQ_KIND_PITCHED_DRUM) continue;
    uint8_t top = n[i].note;
    if (k == USEQ_KIND_CHORD) {
      const uint8_t type = useq_chord_type(n[i].aux) % USEQ_CHORD_COUNT;
      const int16_t t = (int16_t)n[i].note + useq_chord_intervals[type][useq_chord_count(n[i].aux) - 1];
      top = (uint8_t)(t > 127 ? 127 : t);
    }
    if (n[i].note < lo) lo = n[i].note;
    if (top > hi) hi = top;
    any = true;
  }
  return any;
}

USEQ_FLASHMEM uint8_t useq_pattern_usage(const UseqStore& st, uint8_t p, uint8_t* chains, uint8_t max) {
  uint8_t found = 0;
  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++) {
    for (uint8_t s = 0; s < USEQ_CHAIN_SLOTS; s++) {
      const uint8_t pat = st.chain((uint8_t)c).slot[s].pattern;
      if (pat == USEQ_NONE) break;
      if (pat == p) {
        if (found < max && chains) chains[found] = (uint8_t)c;
        if (found < 255) found++;
        break;
      }
    }
  }
  return found;
}

USEQ_FLASHMEM uint16_t useq_events_beyond_length(const UseqStore& st, uint8_t p) {
  const uint8_t len = patLen(st, p);
  const uint16_t first = st.findStepBegin(p, len);
  return (uint16_t)(st.noteCount(p) - first);
}

