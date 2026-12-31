// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_io.cpp : save / load (own text format) and import of the
//                       LSDJ sequencer and the Live Sequencer
// ============================================================================
#include "sequencer/unified_seq_config.h"


#include "sequencer/unified_seq_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "config.h"
#include <new>

namespace {

  // ============================================================================
  //  Paths
  // ============================================================================
  USEQ_FLASHMEM void perfPath(char* out, size_t n, uint8_t perf, const char* name) {
    snprintf(out, n, PSTR("/%s/%u/%s"), PERFORMANCE_CONFIG_PATH, perf, name);
  }

  // ============================================================================
  //  Writer: one formatted line at a time
  // ============================================================================
  struct Out {
    UseqFileIO& io;
    bool ok = true;
    explicit Out(UseqFileIO& f) : io(f) {}
    USEQ_FLASHMEM void line(const char* fmt, ...) {
      char b[200];
      va_list ap;
      va_start(ap, fmt);
      vsnprintf(b, sizeof(b) - 2, fmt, ap);
      va_end(ap);
      strcat(b, PSTR("\n"));
      if (ok) ok = io.write(b);
    }
  };

  // ============================================================================
  //  Tiny reader for the JSON files of the old sequencers (numbers, arrays of
  //  numbers, nested arrays, flat objects and one string). Only reading.
  // ============================================================================
  USEQ_FLASHMEM inline bool isWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

  // value position after  "key":   (searching from b to e), or nullptr
  USEQ_FLASHMEM const char* jfind(const char* b, const char* e, const char* key) {
    const size_t kl = strlen(key);
    for (const char* p = b; p + kl + 2 < e; p++) {
      if (*p != '"' || strncmp(p + 1, key, kl) != 0 || p[kl + 1] != '"') continue;
      const char* q = p + kl + 2;
      while (q < e && isWs(*q)) q++;
      if (q < e && *q == ':') {
        q++;
        while (q < e && isWs(*q)) q++;
        return q;
      }
    }
    return nullptr;
  }

  // number (also true / false); advances p
  USEQ_FLASHMEM bool jint(const char*& p, const char* e, int32_t& v) {
    while (p < e && (isWs(*p) || *p == ',')) p++;
    if (p >= e) return false;
    if (*p == 't') { v = 1; p += 4; return true; }
    if (*p == 'f') { v = 0; p += 5; return true; }
    if (*p == 'n') { v = 0; p += 4; return true; }
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    if (p >= e || *p < '0' || *p > '9') return false;
    int32_t r = 0;
    while (p < e && *p >= '0' && *p <= '9') r = r * 10 + (*p++ - '0');
    if (p < e && *p == '.') { p++; while (p < e && *p >= '0' && *p <= '9') p++; }   // drop decimals
    v = neg ? -r : r;
    return true;
  }

  USEQ_FLASHMEM int32_t jintKey(const char* b, const char* e, const char* key, int32_t def) {
    const char* p = jfind(b, e, key);
    int32_t v;
    return (p && jint(p, e, v)) ? v : def;
  }

  // array of numbers -> bytes (values clamped to 0..255); returns the count read
  USEQ_FLASHMEM int jbytes(const char* b, const char* e, const char* key, uint8_t* out, int max) {
    const char* p = jfind(b, e, key);
    if (!p || *p != '[') return 0;
    p++;
    int n = 0;
    int32_t v;
    while (n < max) {
      while (p < e && (isWs(*p) || *p == ',')) p++;
      if (p >= e || *p == ']') break;
      if (!jint(p, e, v)) break;
      out[n++] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
    return n;
  }

  // end of the object or array starting at p ('{' or '[')
  USEQ_FLASHMEM const char* jend(const char* p, const char* e) {
    int depth = 0;
    bool str = false;
    for (; p < e; p++) {
      if (str) { if (*p == '"') str = false; continue; }
      if (*p == '"') str = true;
      else if (*p == '{' || *p == '[') depth++;
      else if (*p == '}' || *p == ']') { if (--depth == 0) return p + 1; }
    }
    return e;
  }

  USEQ_FLASHMEM uint8_t hexNib(char c) {
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10);
    return 0;
  }

  // ============================================================================
  //  Small growing array (PSRAM)
  // ============================================================================
  template <typename T>
  struct Vec {
    T* d = nullptr;
    uint32_t n = 0, cap = 0;
    USEQ_FLASHMEM bool push(const T& v) {
      if (n == cap) {
        const uint32_t nc = cap ? cap * 2 : 64;
        T* nd = (T*)useq_malloc(sizeof(T) * nc);
        if (!nd) return false;
        if (n) memcpy(nd, d, sizeof(T) * n);
        useq_free(d);
        d = nd;
        cap = nc;
      }
      d[n++] = v;
      return true;
    }
    USEQ_FLASHMEM void clear() { n = 0; }
    ~Vec() { useq_free(d); }
  };

  // ============================================================================
  //  Instruments
  // ============================================================================
}  // namespace

USEQ_FLASHMEM uint8_t useq_dest_from_old_instrument(uint8_t i) {
  if (i >= 16 && i <= 64) return i;              // USB 16-31, DIN 32-47, INT 48-63, CV 64: same codes
  switch (i) {
  case 0:  return USEQ_INS_DX1;
  case 1:  return USEQ_INS_DX2;
  case 2:  return USEQ_INS_EPIANO;
  case 3:  return USEQ_INS_MSYNTH1;
  case 4:  return USEQ_INS_MSYNTH2;
  case 5:  return USEQ_INS_BRAIDS;
  case 6:  return USEQ_INS_MSP1;
  case 7:  return USEQ_INS_MSP2;
  case 8:  return USEQ_INS_TRIO;
  case 9:  return USEQ_INS_ANALOG;
  case 70: return USEQ_INS_DX3;
  case 71: return USEQ_INS_DX4;
  case 72: return USEQ_INS_GRANULAR;
  default: return USEQ_INS_DX1;
  }
}

USEQ_FLASHMEM uint8_t useq_dest_from_live(uint8_t device, uint8_t ins) {
  if (device >= 1 && device <= 3) {
    const uint8_t ch = (uint8_t)((ins % 16) + 1);        // as livesequencer.cpp updateTrackChannels()
    const uint8_t base = device == 1 ? USEQ_DEST_USB_BASE : (device == 2 ? USEQ_DEST_DIN_BASE : USEQ_DEST_INT_BASE);
    return (uint8_t)(base + ch - 1);
  }
  switch (ins) {
  case 0:  return USEQ_INS_DRUM;
  case 1:  return USEQ_INS_DX1;
  case 2:  return USEQ_INS_DX2;
  case 3:  return USEQ_INS_EPIANO;
  case 4:  return USEQ_INS_MSYNTH1;
  case 5:  return USEQ_INS_MSYNTH2;
  case 6:  return USEQ_INS_BRAIDS;
  case 7:  return USEQ_INS_MSP1;
  case 8:  return USEQ_INS_MSP2;
  case 9:  return USEQ_INS_SLICES;
  case 10: return USEQ_INS_TRIO;
  case 11: return USEQ_INS_ANALOG;
  case 70: return USEQ_INS_DX3;
  case 71: return USEQ_INS_DX4;
  case 72: return USEQ_INS_GRANULAR;
  default: return USEQ_INS_DX1;
  }
}

USEQ_FLASHMEM void useq_track_from_dest(UseqTrack& t, uint8_t dest) {
  if (dest >= USEQ_DEST_USB_BASE && dest < USEQ_DEST_USB_BASE + 16) { t.device = USEQ_DEV_MIDI_USB; t.channel = dest - USEQ_DEST_USB_BASE + 1; }
  else if (dest >= USEQ_DEST_DIN_BASE && dest < USEQ_DEST_DIN_BASE + 16) { t.device = USEQ_DEV_MIDI_DIN; t.channel = dest - USEQ_DEST_DIN_BASE + 1; }
  else if (dest >= USEQ_DEST_INT_BASE && dest < USEQ_DEST_INT_BASE + 16) { t.device = USEQ_DEV_MIDI_INT; t.channel = dest - USEQ_DEST_INT_BASE + 1; }
  else if (dest == USEQ_DEST_CV) { t.device = USEQ_DEV_CV; }
  else { t.device = USEQ_DEV_INTERNAL; t.instrument = useq_ins_valid(dest) ? dest : (uint8_t)USEQ_INS_DX1; }
}

// ============================================================================
//  Own format: save
// ============================================================================
USEQ_FLASHMEM bool useq_saved_exists(UseqFileIO& io, uint8_t perf) {
  char path[48];
  perfPath(path, sizeof(path), perf, PSTR("useq.txt"));
  return io.exists(path);
}

// counts the saves of the project in memory (no clock: the backups are told
// apart by this number)
static uint32_t s_saveNo = 0;
USEQ_FLASHMEM uint32_t useq_save_number() { return s_saveNo; }

static bool useq_write(UseqFileIO& io, const UseqStore& st, const UseqEngine& eng, const char* path);

USEQ_FLASHMEM bool useq_save(UseqFileIO& io, const UseqStore& st, const UseqEngine& eng, uint8_t perf) {
  if (!st.isReady()) return false;
  char path[48], tmp[48], a[48], b[48];
  snprintf(path, sizeof(path), PSTR("/%s/%u"), PERFORMANCE_CONFIG_PATH, perf);
  io.makeDir(path);
  perfPath(path, sizeof(path), perf, PSTR("useq.txt"));
  perfPath(tmp, sizeof(tmp), perf, PSTR("useq.tmp"));
  s_saveNo++;
  // 1. the new version into useq.tmp
  if (!useq_write(io, st, eng, tmp)) {
    io.removeFile(tmp);
    s_saveNo--;
    return false;                                      // useq.txt and the backups untouched
  }
  // 2. the older versions move on, 3. useq.tmp becomes useq.txt
  const bool hadCurrent = io.exists(path);
  if (hadCurrent) {
    char n[12];
    snprintf(n, sizeof(n), PSTR("useq%u.bak"), USEQ_BACKUPS);
    perfPath(a, sizeof(a), perf, n);
    io.removeFile(a);                                  // the oldest goes
    for (uint8_t i = USEQ_BACKUPS; i > 1; i--) {
      snprintf(n, sizeof(n), PSTR("useq%u.bak"), i - 1);
      perfPath(a, sizeof(a), perf, n);
      snprintf(n, sizeof(n), PSTR("useq%u.bak"), i);
      perfPath(b, sizeof(b), perf, n);
      if (io.exists(a)) io.renameFile(a, b);
    }
    perfPath(a, sizeof(a), perf, PSTR("useq1.bak"));
    if (!io.renameFile(path, a)) {
      // no rename on this port: save directly as before (no backups)
      io.removeFile(tmp);
      return useq_write(io, st, eng, path);
    }
  }
  if (!io.renameFile(tmp, path)) return useq_write(io, st, eng, path);
  return true;
}

USEQ_FLASHMEM static bool useq_write(UseqFileIO& io, const UseqStore& st, const UseqEngine& eng, const char* path) {
  if (!io.openWrite(path)) return false;
  Out o(io);

  o.line(PSTR("USEQ 2"));
  o.line(PSTR("INSTIDS %u"), (unsigned)USEQ_INSTIDS);   // the instrument codes' numbering (unified_seq_io.h)
  o.line(PSTR("SAVENO %lu"), (unsigned long)s_saveNo);
  o.line(PSTR("BPM %d"), (int)(eng.bpm() * 10.0f + 0.5f));
  o.line(PSTR("CLOCK %u"), eng.clockMode());
  o.line(PSTR("LOOP %u %u"), st.song().loopStart, st.song().loopEnd);
  o.line(PSTR("ARRANGER %u %u"), st.song().arranger, st.song().partSwitch);
  o.line(PSTR("TAPEMUTE %u"), st.song().tapeMute);       // TAPE1-4 (the song track's layers) muted
  for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {    // TAPE1-4: their instruments (their notes: TAPE lines)
    const UseqTapeCfg& c = useqTapeCfg[l];
    o.line(PSTR("TAPEINS %u %u %u %u %u"), l, c.device, c.instrument, c.channel, c.quantize);
  }
  {                                                  // song grid: mode, bars per row, start, end, loop; rows with layers
    const UseqSong& sg = st.song();
    o.line(PSTR("GRID %u %u %u %u %u"), sg.gridMode, sg.gridBars, sg.gridStart, sg.gridEnd, sg.gridLoop);
    for (uint8_t r = 0; r < USEQ_GRID_ROWS; r++) {
      bool any = false;
      for (uint8_t t = 0; t < USEQ_LIVE_TRACKS; t++) any |= sg.grid[r][t] != 0;
      if (!any) continue;
      const uint8_t* g = sg.grid[r];
      o.line(PSTR("GRIDROW %u %u %u %u %u %u %u %u %u %u %u %u %u"), r,
        g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7], g[8], g[9], g[10], g[11]);
    }
  }
  o.line(PSTR("ZONES %u %u %u %u %u"), st.song().chordZoneLo, st.song().chordZoneHi, st.song().songZoneLo,
    st.song().songZoneOn, st.song().chordAutostart);
  for (uint8_t i = 0; i < USEQ_SONG_PARTS; i++) {
    const UseqSongPart& pt = st.song().parts[i];
    if (pt.startRow == USEQ_NONE) continue;
    char nm[9];
    uint8_t k = 0;
    for (; k < 8 && pt.name[k]; k++) nm[k] = pt.name[k] == ' ' ? '_' : pt.name[k];   // one token
    nm[k] = 0;
    o.line(PSTR("PART %u %u %u %u %s"), i, pt.startRow, pt.endRow, pt.color, k ? nm : "-");
    if (pt.contRow != USEQ_NONE) o.line(PSTR("PARTCONT %u %u"), i, pt.contRow);   // the continue row
  }

  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    const UseqTrack& k = st.track(t);
    const UseqArpConfig& a = k.arp;
    // o.line("TRACK %u %u %u %u %u %u %u %d %d %u %u %u %u %u %u %u %u %u %u %u %u %u %d %u %u %u %d %u",
    //        t, k.mode, k.device, k.instrument, k.channel, k.quantize, k.velocity, k.swing, k.transpose,
    //        k.layerMute, k.flags & (USEQ_TRK_MUTE | USEQ_TRK_SOLO), k.harmonize,
    //        a.enabled, a.mode, a.rate, a.octaves, a.gate, a.steps, a.maxNotes, a.euclid, a.euclidOffs,
    //        a.velocity, a.octShift, a.latch, a.noteRepeat, a.freerun, a.swing, k.newLen);

    // the last field (arp fade) was added later; older files read it as on
    o.line(PSTR("TRACK %u %u %u %u %u %u %u %d %d %u %u %u %u %u %u %u %u %u %u %u %u %d %u %u %u %d %u %u %u"),
      t, k.mode, k.device, k.instrument, k.channel, k.quantize, k.velocity, k.swing, k.transpose,
      k.layerMute, k.flags & (USEQ_TRK_MUTE | USEQ_TRK_SOLO), k.harmonize,
      a.enabled, a.mode, a.rate, a.octaves, a.gate, a.steps, a.maxNotes, a.euclid, a.euclidOffs,
      a.velocity, a.octShift, a.latch, a.noteRepeat, a.freerun, a.swing, a.fade ? 1u : 0u, k.chordVoices);
  }

  for (uint16_t r = 0; r < USEQ_SONG_ROWS; r++) {
    bool used = false;
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) used |= st.songCell((uint8_t)r, t) != USEQ_NONE;
    if (!used) continue;
    char b[120];
    int n = snprintf(b, sizeof(b), PSTR("ROW %u"), r);
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) n += snprintf(b + n, sizeof(b) - n, PSTR(" %u"), st.songCell((uint8_t)r, t));
    o.line(PSTR("%s"), b);
  }

  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++) {
    const uint8_t len = st.chainLength((uint8_t)c);
    if (!len) continue;
    char b[200];
    int n = snprintf(b, sizeof(b), PSTR("CHAIN %u %u"), c, len);
    for (uint8_t s = 0; s < len; s++) {
      const UseqChainSlot& x = st.chain((uint8_t)c).slot[s];
      n += snprintf(b + n, sizeof(b) - n, PSTR(" %u %d %u %u"), x.pattern, x.transpose, x.layerMask, x.repeat);
    }
    o.line(PSTR("%s"), b);
  }

  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    for (uint8_t s = 0; s < USEQ_TAPE_SEGMENTS; s++)
      if (st.tapeSegment(t, s) != USEQ_NONE) o.line(PSTR("TAPE %u %u %u"), t, s, st.tapeSegment(t, s));
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    if (st.track(t).livePattern != USEQ_NONE) o.line(PSTR("LIVE %u %u"), t, st.track(t).livePattern);
  o.line(PSTR("LIVELEN %u"), st.song().liveDefaultLen);
  if (st.song().freeLen) o.line(PSTR("FREELEN %u"), st.song().freeLen);
  for (uint16_t i = 0; i < st.songAutoCount(); i++) {
    const UseqSongAuto& a = st.songAuto(i);
    o.line(PSTR("SAUTO %lu %u %u %u %u"), (unsigned long)a.tick, a.track, a.layer, a.mute, a.songLayer);
  }

  for (uint16_t p = 0; p < USEQ_NUM_PATTERNS && o.ok; p++) {
    const UseqPatternHeader& h = st.header((uint8_t)p);
    const bool defaultHdr = h.length == 16 && h.chance == 100 && h.velVar == 0 && h.color == 0 &&
      (h.flags & ~USEQ_PAT_TAPE) == 0;
    if (st.isPatternEmpty((uint8_t)p) && defaultHdr && !st.patternIsTape((uint8_t)p)) continue;
    o.line(PSTR("PAT %u %u %u %u %u %u %u"), p, h.length, h.viewHint, h.chance, h.velVar, h.color, h.flags);
    const UseqNote* n = st.notes((uint8_t)p);
    for (uint16_t i = 0; i < st.noteCount((uint8_t)p) && o.ok; i++)
      o.line(PSTR("N %u %u %u %u %u %u %u"), n[i].step, n[i].tick, n[i].note, n[i].vel, n[i].len, n[i].flags, n[i].aux);
    const UseqFx* f = st.fx((uint8_t)p);
    for (uint16_t i = 0; i < st.fxCount((uint8_t)p) && o.ok; i++)
      o.line(PSTR("F %u %u %u %u %u %u"), f[i].step, f[i].slot, f[i].cmd, f[i].val, f[i].target, f[i].flags);
  }
  o.line(PSTR("END"));
  io.close();
  return o.ok;
}

// ============================================================================
//  Own format: load
// ============================================================================
namespace {
  struct Tok {
    const char* p;
    USEQ_FLASHMEM long next(long def = 0) {
      while (*p == ' ' || *p == '\t') p++;
      if (!*p || *p == '\r' || *p == '\n') return def;
      char* end;
      const long v = strtol(p, &end, 10);
      if (end == p) return def;
      p = end;
      return v;
    }
  };
}  // namespace

// ---------------------------------------------------------------------------
//  SONG patterns: one layer
// ---------------------------------------------------------------------------
USEQ_FLASHMEM static bool flattenPattern(UseqStore& st, uint8_t p, uint8_t mask) {
  const uint16_t n = st.noteCount(p);
  if (!n) return false;
  UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * n);
  if (!buf) return false;
  uint16_t k = 0;
  bool change = false;
  for (uint16_t i = 0; i < n; i++) {
    UseqNote e = st.notes(p)[i];
    if (!((mask >> e.layer()) & 1)) { change = true; continue; }   // layer was switched off: drop
    if (e.layer()) { e.setLayer(0); change = true; }
    buf[k++] = e;
  }
  if (change) st.replaceNotes(p, buf, k);                          // duplicates: the louder stays
  useq_free(buf);
  return change;
}

// 12 SONG tracks (1-12) and 12 LIVE tracks (13-24); older files had LIVE /
// TAPE tracks anywhere: they move to a free track of the LIVE part
USEQ_FLASHMEM void useq_fix_parts(UseqStore& st) {
  auto freeLive = [&](uint8_t j) {
    const UseqTrack& k = st.track(j);
    if (k.livePattern != USEQ_NONE || st.tapeLengthSteps(j) > 0) return false;
    for (uint16_t i = 0; i < st.songAutoCount(); i++) if (st.songAuto(i).track == j) return false;
    return true;
    };
  for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) {
    if (st.track(t).mode == USEQ_TRACK_PATTERN) continue;
    for (uint8_t j = USEQ_LIVE_FIRST; j < USEQ_NUM_TRACKS; j++) {
      if (!freeLive(j)) continue;
      st.swapTracks(t, j);
      st.track(t) = UseqTrack();                       // a fresh SONG track stays behind
      break;
    }
    if (st.track(t).mode != USEQ_TRACK_PATTERN) st.track(t).mode = USEQ_TRACK_PATTERN;   // no room: SONG
  }
  // LIVE part: always LIVE. A TAPE track of an older project becomes a LIVE
  // track; its tape (layers 1-4) is its part of the song track (TAPE1-4).
  for (uint8_t t = USEQ_LIVE_FIRST; t < USEQ_NUM_TRACKS; t++)
    if (st.track(t).mode != USEQ_TRACK_LIVE) st.track(t).mode = USEQ_TRACK_LIVE;
}

USEQ_FLASHMEM uint16_t useq_flatten_song_patterns(UseqStore& st) {
  if (!st.isReady()) return 0;
  // pass 1: the slot masks of every pattern (up to 4 different ones)
  struct Masks { uint8_t m[4]; uint8_t n; uint8_t copy[4]; };
  Masks* pm = (Masks*)useq_malloc(sizeof(Masks) * USEQ_NUM_PATTERNS);
  if (!pm) return 0;
  memset(pm, 0, sizeof(Masks) * USEQ_NUM_PATTERNS);
  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++) {
    const uint8_t len = st.chainLength((uint8_t)c);
    for (uint8_t s = 0; s < len; s++) {
      const UseqChainSlot& sl = st.chain((uint8_t)c).slot[s];
      if (sl.pattern == USEQ_NONE || st.patternIsHidden(sl.pattern)) continue;
      Masks& x = pm[sl.pattern];
      const uint8_t m = sl.layerMask & 0x0F;
      bool known = false;
      for (uint8_t i = 0; i < x.n; i++) if (x.m[i] == m) known = true;
      if (!known && x.n < 4) { x.m[x.n] = m; x.copy[x.n] = sl.pattern; x.n++; }
    }
  }
  uint16_t changed = 0;
  for (uint16_t p = 0; p < USEQ_NUM_PATTERNS; p++) {
    if (st.patternIsHidden((uint8_t)p)) continue;
    Masks& x = pm[p];
    bool layered = false;
    for (uint16_t i = 0; i < st.noteCount((uint8_t)p) && !layered; i++) layered = st.notes((uint8_t)p)[i].layer() != 0;
    const bool needs = layered || (x.n > 0 && (x.n > 1 || x.m[0] != 0x0F));
    if (!needs) continue;
    // further masks: copies of the original first
    for (uint8_t i = 1; i < x.n; i++) {
      const uint8_t q = st.findFreePattern();
      if (q == USEQ_NONE || !st.copyPattern((uint8_t)p, q)) { x.copy[i] = (uint8_t)p; continue; }
      flattenPattern(st, q, x.m[i]);
      x.copy[i] = q;
      changed++;
    }
    if (flattenPattern(st, (uint8_t)p, x.n ? x.m[0] : 0x0F)) changed++;
  }
  // pass 2: slots point to their pattern copy, all slot masks are "all layers"
  for (uint16_t c = 0; c < USEQ_NUM_CHAINS; c++) {
    const uint8_t len = st.chainLength((uint8_t)c);
    for (uint8_t s = 0; s < len; s++) {
      UseqChainSlot& sl = st.chain((uint8_t)c).slot[s];
      if (sl.pattern == USEQ_NONE || st.patternIsHidden(sl.pattern)) continue;
      const Masks& x = pm[sl.pattern];
      const uint8_t m = sl.layerMask & 0x0F;
      for (uint8_t i = 0; i < x.n; i++) if (x.m[i] == m) { sl.pattern = x.copy[i]; break; }
      sl.layerMask = 0x0F;
    }
  }
  useq_free(pm);
  return changed;
}

static bool useq_load_file(UseqFileIO& io, UseqStore& st, UseqEngine& eng, const char* path, uint8_t perf);

// ---------------------------------------------------------------------------
//  The instrument codes' numbering (INSTIDS, unified_seq_io.h)
// ---------------------------------------------------------------------------
static uint8_t s_loadIds = USEQ_IDS_FILE;
USEQ_FLASHMEM uint8_t useq_load_ids() { return s_loadIds; }

// an instrument code of the old numbering (no INSTIDS line) in today's:
// this tree's LXR 67 and plugin slots 68..75 moved to 200, 201..208; upstream's
// codes (its VintageSynthCollection's 67..81) stay
USEQ_FLASHMEM uint8_t useq_ins_from_old(uint8_t c, bool upstream) {
  if (upstream || c < 67 || c > 75) return c;
  return c == 67 ? (uint8_t)USEQ_INS_LXRDRUMS : (uint8_t)(USEQ_INS_PLUGIN + (c - 68));
}

namespace {
  // the codes 67..81 the project uses: bit c - 67 (tracks, TAPE1-4, FX INS and FX targets)
  USEQ_FLASHMEM uint16_t oldCodesUsed(const UseqStore& st) {
    uint16_t m = 0;
    auto use = [&](uint8_t c) { if (c >= 67 && c <= 81) m |= (uint16_t)(1u << (c - 67)); };
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
      if (st.track(t).device == USEQ_DEV_INTERNAL) use(st.track(t).instrument);
    for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)
      if (useqTapeCfg[l].device == USEQ_DEV_INTERNAL) use(useqTapeCfg[l].instrument);
    for (uint16_t p = 0; p < USEQ_NUM_PATTERNS; p++) {
      const UseqFx* f = st.fx((uint8_t)p);
      for (uint16_t i = 0; i < st.fxCount((uint8_t)p); i++) {
        if (f[i].cmd == USEQ_FX_INS) use(f[i].val);
        if (f[i].target != USEQ_FX_TARGET_TRACK) use(f[i].target);
      }
    }
    return m;
  }

  // a file without INSTIDS: whose numbering. Upstream's when the project uses
  // a code past this tree's old ones (76..81), or when the performance looks
  // like upstream's (vintage.json, and neither plugins.json nor lxrdrums.json);
  // else this tree's old one
  USEQ_FLASHMEM bool oldIdsAreUpstream(UseqFileIO& io, const UseqStore& st, uint8_t perf) {
    if (oldCodesUsed(st) & ~(uint16_t)0x1FF) return true;
    if (perf == 0xFF) return false;
    char path[48];
    perfPath(path, sizeof(path), perf, PSTR("vintage.json"));
    if (!io.exists(path)) return false;
    perfPath(path, sizeof(path), perf, PSTR("plugins.json"));
    if (io.exists(path)) return false;
    perfPath(path, sizeof(path), perf, PSTR("lxrdrums.json"));
    return !io.exists(path);
  }

  USEQ_FLASHMEM void remapOldIds(UseqStore& st) {
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
      UseqTrack& k = st.track(t);
      if (k.device == USEQ_DEV_INTERNAL) k.instrument = useq_ins_from_old(k.instrument, false);
    }
    for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)
      if (useqTapeCfg[l].device == USEQ_DEV_INTERNAL) useqTapeCfg[l].instrument = useq_ins_from_old(useqTapeCfg[l].instrument, false);
    for (uint16_t p = 0; p < USEQ_NUM_PATTERNS; p++) {
      const uint16_t n = st.fxCount((uint8_t)p);
      if (!n) continue;
      const UseqFx* f = st.fx((uint8_t)p);
      bool changed = false;
      for (uint16_t i = 0; i < n && !changed; i++)
        changed = (f[i].cmd == USEQ_FX_INS && useq_ins_from_old(f[i].val, false) != f[i].val)
          || (f[i].target != USEQ_FX_TARGET_TRACK && useq_ins_from_old(f[i].target, false) != f[i].target);
      if (!changed) continue;
      UseqFx* c = (UseqFx*)useq_malloc(sizeof(UseqFx) * n);
      if (!c) continue;
      memcpy(c, f, sizeof(UseqFx) * n);
      for (uint16_t i = 0; i < n; i++) {
        if (c[i].cmd == USEQ_FX_INS) c[i].val = useq_ins_from_old(c[i].val, false);
        if (c[i].target != USEQ_FX_TARGET_TRACK) c[i].target = useq_ins_from_old(c[i].target, false);
      }
      st.replaceFx((uint8_t)p, c, n);
      useq_free(c);
    }
  }
}  // namespace

USEQ_FLASHMEM bool useq_uses_instrument(const UseqStore& st, uint8_t code) {
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
    if (st.track(t).device == USEQ_DEV_INTERNAL && st.track(t).instrument == code) return true;
  for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)
    if (useqTapeCfg[l].device == USEQ_DEV_INTERNAL && useqTapeCfg[l].instrument == code) return true;
  for (uint16_t p = 0; p < USEQ_NUM_PATTERNS; p++) {
    const UseqFx* f = st.fx((uint8_t)p);
    for (uint16_t i = 0; i < st.fxCount((uint8_t)p); i++)
      if ((f[i].cmd == USEQ_FX_INS && f[i].val == code) || f[i].target == code) return true;
  }
  return false;
}

USEQ_FLASHMEM bool useq_load(UseqFileIO& io, UseqStore& st, UseqEngine& eng, uint8_t perf) {
  char path[48];
  perfPath(path, sizeof(path), perf, PSTR("useq.txt"));
  if (useq_load_file(io, st, eng, path, perf)) return true;
  s_saveNo = 0;                                       // a new project: its saves count from 1
  return false;
}

USEQ_FLASHMEM bool useq_restore_backup(UseqFileIO& io, UseqStore& st, UseqEngine& eng, uint8_t perf, uint8_t n) {
  if (n < 1 || n > USEQ_BACKUPS) return false;
  char name[12], path[48];
  snprintf(name, sizeof(name), PSTR("useq%u.bak"), n);
  perfPath(path, sizeof(path), perf, name);
  if (!io.exists(path)) return false;
  const uint32_t keep = s_saveNo;                     // the next save goes on counting
  const bool ok = useq_load_file(io, st, eng, path, perf);
  if (ok && s_saveNo < keep) s_saveNo = keep;
  return ok;
}

USEQ_FLASHMEM bool useq_backup_info(UseqFileIO& io, uint8_t perf, uint8_t n, uint32_t& saveNo) {
  saveNo = 0;
  if (n < 1 || n > USEQ_BACKUPS) return false;
  char name[12], path[48], line[64];
  snprintf(name, sizeof(name), PSTR("useq%u.bak"), n);
  perfPath(path, sizeof(path), perf, name);
  if (!io.exists(path) || !io.openRead(path)) return false;
  for (uint8_t i = 0; i < 4 && io.readLine(line, sizeof(line)) >= 0; i++)   // in the first lines
    if (!strncmp(line, PSTR("SAVENO "), 7)) { saveNo = (uint32_t)strtoul(line + 7, nullptr, 10); break; }
  io.close();
  return true;
}

// the notes of TAPE n (layer n) in a LIVE track's tape into the TAPE's own tape
USEQ_FLASHMEM static void useq_tape_move_in(UseqStore& st, uint8_t track, uint8_t tape) {
  const uint8_t bit = (uint8_t)(1 << tape), dst = useq_tape_store(tape);
  for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
    const uint8_t p = st.tapeSegment(track, sg);
    if (p == USEQ_NONE) continue;
    bool any = false;
    for (uint16_t i = 0; i < st.noteCount(p) && !any; i++) any = ((bit >> st.notes(p)[i].layer()) & 1) != 0;
    if (!any) continue;
    const uint8_t q = st.tapeEnsureSegment(dst, sg);
    if (q == USEQ_NONE) return;
    bool ok = true;
    for (uint16_t i = 0; i < st.noteCount(p); i++) {
      const UseqNote n = st.notes(p)[i];
      if (((bit >> n.layer()) & 1) && st.insertNote(q, n, USEQ_DUP_KEEP_LOUDER) < 0) ok = false;
    }
    if (!ok) return;
    st.removeNotes(p, 0, USEQ_MAX_STEPS - 1, bit);
  }
}

USEQ_FLASHMEM static bool useq_load_file(UseqFileIO& io, UseqStore& st, UseqEngine& eng, const char* path, uint8_t perf) {
  if (!st.isReady() || !io.openRead(path)) return false;
  s_saveNo = 0;
  long instIds = 0;                           // INSTIDS, 0: none (the old numbering)

  char line[220];
  if (io.readLine(line, sizeof(line)) < 0 || strncmp(line, PSTR("USEQ "), 5) != 0) { io.close(); return false; }

  st.clearAll();
  useq_tape_cfg_reset();                      // a file without TAPEINS lines: DX1-DX4
  uint8_t tapeCfgTrack[USEQ_NUM_LAYERS];      // TAPECFG (test version): where its TAPE notes are
  memset(tapeCfgTrack, USEQ_NONE, sizeof(tapeCfgTrack));
  Vec<UseqNote> notes;
  Vec<UseqFx> fx;
  int16_t curPat = -1;
  auto flush = [&]() {
    if (curPat < 0) return;
    st.replaceNotes((uint8_t)curPat, notes.d, (uint16_t)(notes.n > USEQ_MAX_NOTES_PER_PATTERN ? USEQ_MAX_NOTES_PER_PATTERN : notes.n));
    st.replaceFx((uint8_t)curPat, fx.d, (uint16_t)(fx.n > USEQ_MAX_FX_PER_PATTERN ? USEQ_MAX_FX_PER_PATTERN : fx.n));
    notes.clear();
    fx.clear();
    curPat = -1;
    };

  while (io.readLine(line, sizeof(line)) >= 0) {
    char kw[16] = { 0 };
    uint8_t k = 0;
    const char* p = line;
    while (*p && *p != ' ' && k < 15) kw[k++] = *p++;
    Tok t{ p };
    if (!strcmp(kw, "N") && curPat >= 0) {
      UseqNote n;
      n.step = (uint8_t)t.next(); n.tick = (uint8_t)t.next(); n.note = (uint8_t)t.next(); n.vel = (uint8_t)t.next();
      n.len = (uint16_t)t.next(); n.flags = (uint8_t)t.next(); n.aux = (uint8_t)t.next();
      notes.push(n);
    }
    else if (!strcmp(kw, "F") && curPat >= 0) {
      UseqFx f;
      f.step = (uint8_t)t.next(); f.slot = (uint8_t)t.next(); f.cmd = (uint8_t)t.next(); f.val = (uint8_t)t.next();
      f.target = (uint8_t)t.next(255); f.flags = (uint8_t)t.next();
      fx.push(f);
    }
    else if (!strcmp(kw, PSTR("PAT"))) {
      flush();
      const long id = t.next(-1);
      if (id < 0 || id >= USEQ_NUM_PATTERNS) continue;
      curPat = (int16_t)id;
      UseqPatternHeader& h = st.header((uint8_t)id);
      h.length = (uint8_t)t.next(16);
      h.viewHint = (uint8_t)t.next(USEQ_VIEW_INST);
      h.chance = (uint8_t)t.next(100);
      h.velVar = (uint8_t)t.next(0);
      h.color = (uint8_t)t.next(0);
      h.flags = (uint8_t)t.next(0);
      if (h.length < 1 || h.length > USEQ_MAX_STEPS) h.length = 16;
      if (h.viewHint >= USEQ_VIEW_COUNT) h.viewHint = USEQ_VIEW_INST;   // a type from a newer firmware
      st.touch((uint8_t)id);
    }
    else if (!strcmp(kw, PSTR("TRACK"))) {
      const long id = t.next(-1);
      if (id < 0 || id >= USEQ_NUM_TRACKS) continue;
      UseqTrack& x = st.track((uint8_t)id);
      UseqArpConfig& a = x.arp;
      x.mode = (uint8_t)t.next(); x.device = (uint8_t)t.next(); x.instrument = (uint8_t)t.next();
      x.channel = (uint8_t)t.next(1); x.quantize = (uint8_t)t.next(USEQ_Q_16); x.velocity = (uint8_t)t.next();
      x.swing = (int8_t)t.next(); x.transpose = (int8_t)t.next(); x.layerMute = (uint8_t)t.next();
      x.flags = (uint8_t)t.next(); x.harmonize = (uint8_t)t.next();
      a.enabled = (uint8_t)t.next(); a.mode = (uint8_t)t.next(); a.rate = (uint8_t)t.next(USEQ_Q_16);
      a.octaves = (uint8_t)t.next(1); a.gate = (uint8_t)t.next(50); a.steps = (uint8_t)t.next();
      a.maxNotes = (uint8_t)t.next(); a.euclid = (uint8_t)t.next(); a.euclidOffs = (uint8_t)t.next();
      a.velocity = (uint8_t)t.next(); a.octShift = (int8_t)t.next(); a.latch = (uint8_t)t.next();
      a.noteRepeat = (uint8_t)t.next(); a.freerun = (uint8_t)t.next(); a.swing = (int8_t)t.next();
      // arp fade (a field of an old version stood here: any non-zero value = on)
      a.fade = t.next(1) != 0 ? 1 : 0;
      { const long cv = t.next(0); x.chordVoices = (uint8_t)(cv >= 1 && cv <= 8 ? cv : 0); }   // later field: older files 0
    }
    else if (!strcmp(kw, PSTR("ROW"))) {
      const long r = t.next(-1);
      if (r < 0 || r >= USEQ_SONG_ROWS) continue;
      for (uint8_t tr = 0; tr < USEQ_NUM_TRACKS; tr++) st.setSongCell((uint8_t)r, tr, (uint8_t)t.next(USEQ_NONE));
    }
    else if (!strcmp(kw, PSTR("CHAIN"))) {
      const long c = t.next(-1);
      const long n = t.next(0);
      if (c < 0 || c >= USEQ_NUM_CHAINS) continue;
      for (long s = 0; s < n && s < USEQ_CHAIN_SLOTS; s++) {
        const uint8_t pp = (uint8_t)t.next(USEQ_NONE);
        const int8_t tr = (int8_t)t.next(0);
        const uint8_t m = (uint8_t)t.next(0x0F);
        const uint8_t rp = (uint8_t)t.next(0);
        st.setChainSlot((uint8_t)c, (uint8_t)s, pp, tr, m, rp);
      }
    }
    else if (!strcmp(kw, PSTR("LIVE"))) {
      const long tr = t.next(-1), pp = t.next(-1);
      if (tr >= 0 && tr < USEQ_NUM_TRACKS && pp >= 0 && pp < USEQ_NUM_PATTERNS) st.track((uint8_t)tr).livePattern = (uint8_t)pp;
    }
    else if (!strcmp(kw, PSTR("FREELEN"))) {
      const long l = t.next(0);
      st.song().freeLen = (uint16_t)(l < 0 ? 0 : (l > 65535 ? 65535 : l));
    }
    else if (!strcmp(kw, PSTR("LIVELEN"))) {
      const long l = t.next(64);
      st.song().liveDefaultLen = (uint8_t)(l < 1 ? 1 : (l > USEQ_MAX_STEPS ? USEQ_MAX_STEPS : l));
    }
    else if (!strcmp(kw, PSTR("TAPE"))) {
      const long tr = t.next(-1), sg = t.next(-1), pp = t.next(-1);
      if (tr >= 0 && sg >= 0 && pp >= 0) st.setTapeSegment((uint8_t)tr, (uint8_t)sg, (uint8_t)pp);
    }
    else if (!strcmp(kw, PSTR("BPM"))) {
      eng.setBpm((float)t.next(1200) / 10.0f);
    }
    else if (!strcmp(kw, PSTR("CLOCK"))) {
      eng.setClockMode((UseqClockMode)t.next(0));
    }
    else if (!strcmp(kw, PSTR("LOOP"))) {
      st.song().loopStart = (uint8_t)t.next(USEQ_NONE);
      st.song().loopEnd = (uint8_t)t.next(USEQ_NONE);
    }
    else if (!strcmp(kw, PSTR("ARRANGER"))) {
      st.song().arranger = (uint8_t)t.next(0);
      st.song().partSwitch = (uint8_t)t.next(0);
    }
    else if (!strcmp(kw, PSTR("SAUTO"))) {
      const long tk = t.next(-1), tr = t.next(-1), ly = t.next(-1), mu = t.next(0), sl = t.next(0);
      if (tk >= 0 && tr >= 0 && ly >= 0) st.addSongAuto((uint32_t)tk, (uint8_t)tr, (uint8_t)ly, mu != 0, (uint8_t)(sl >= 0 && sl <= 4 ? sl : 0));
    }
    else if (!strcmp(kw, PSTR("SAVENO"))) {
      s_saveNo = (uint32_t)t.next(0);
    }
    else if (!strcmp(kw, PSTR("TAPEMUTE"))) {
      st.song().tapeMute = (uint8_t)(t.next(0) & 0x0F);
    }
    else if (!strcmp(kw, PSTR("TAPEINS")) || !strcmp(kw, PSTR("TAPECFG"))) {
      // TAPEINS <tape> <device> <instrument> <channel> <quantize>; TAPECFG (a short-lived
      // test version) had <track> <own> before them: its TAPE notes were in that
      // LIVE track's tape, they are moved into the TAPE after loading
      const bool cfg = kw[4] == 'C';
      const long l = t.next(-1);
      long cfgTrack = -1;
      if (cfg) { cfgTrack = t.next(-1); t.next(0); }
      if (cfg && l >= 0 && l < USEQ_NUM_LAYERS && cfgTrack >= USEQ_LIVE_FIRST && cfgTrack < USEQ_NUM_TRACKS)
        tapeCfgTrack[l] = (uint8_t)cfgTrack;
      if (l >= 0 && l < USEQ_NUM_LAYERS) {
        UseqTapeCfg& c = useqTapeCfg[l];
        const long dv = t.next(USEQ_DEV_INTERNAL), in = t.next(USEQ_INS_DX1 + l), ch = t.next(1);
        c.device = (uint8_t)(dv >= 0 && dv <= USEQ_DEV_CV ? dv : USEQ_DEV_INTERNAL);
        c.instrument = (uint8_t)(in >= 0 && in < 256 && useq_ins_valid((uint8_t)in) ? in : USEQ_INS_DX1);
        c.channel = (uint8_t)(ch >= 1 && ch <= 16 ? ch : 1);
        const long q = t.next(0);
        c.quantize = (uint8_t)(q >= 0 && q < USEQ_Q_COUNT ? q : 0);
      }
    }
    else if (!strcmp(kw, PSTR("GRID"))) {
      UseqSong& sg = st.song();
      sg.gridMode = (uint8_t)(t.next(0) != 0);
      const long b = t.next(4);
      sg.gridBars = (uint8_t)(b == 1 || b == 2 || b == 4 || b == 8 ? b : 0);   // 0 = AUTO
      sg.gridStart = (uint8_t)(t.next(0) % USEQ_GRID_ROWS);
      sg.gridEnd = (uint8_t)(t.next(0) % USEQ_GRID_ROWS);
      if (sg.gridEnd < sg.gridStart) sg.gridEnd = sg.gridStart;
      sg.gridLoop = (uint8_t)(t.next(1) != 0);
    }
    else if (!strcmp(kw, PSTR("GRIDROW"))) {
      const long r = t.next(-1);
      if (r >= 0 && r < USEQ_GRID_ROWS)
        for (uint8_t k = 0; k < USEQ_LIVE_TRACKS; k++) st.song().grid[r][k] = (uint8_t)(t.next(0) & 0x0F);
    }
    else if (!strcmp(kw, PSTR("ZONES"))) {
      UseqSong& sg = st.song();
      sg.chordZoneLo = (uint8_t)t.next(0);
      sg.chordZoneHi = (uint8_t)t.next(0);
      sg.songZoneLo = (uint8_t)t.next(48);
      sg.songZoneOn = (uint8_t)t.next(0);
      sg.chordAutostart = (uint8_t)t.next(0);
    }
    else if (!strcmp(kw, PSTR("PART"))) {
      const long i = t.next(-1);
      if (i < 0 || i >= USEQ_SONG_PARTS) continue;
      UseqSongPart& pt = st.song().parts[i];
      pt.startRow = (uint8_t)t.next(USEQ_NONE);
      pt.endRow = (uint8_t)t.next(USEQ_NONE);
      pt.color = (uint8_t)t.next(0);
      while (*t.p == ' ') t.p++;
      uint8_t k = 0;
      for (; k < 8 && t.p[k] && t.p[k] != ' ' && t.p[k] != '\r'; k++) pt.name[k] = t.p[k] == '_' ? ' ' : t.p[k];
      pt.name[k] = 0;
      if (!strcmp(pt.name, "-")) pt.name[0] = 0;
    }
    else if (!strcmp(kw, PSTR("PARTCONT"))) {
      const long i = t.next(-1), r = t.next(-1);
      if (i >= 0 && i < USEQ_SONG_PARTS && r >= 0 && r < USEQ_SONG_ROWS) st.song().parts[i].contRow = (uint8_t)r;
    }
    else if (!strcmp(kw, PSTR("INSTIDS"))) {
      instIds = t.next(0);
    }
    else if (!strcmp(kw, PSTR("END"))) {
      break;
    }
  }
  flush();
  io.close();
  // the old numbering: this tree's (converted) or upstream's (kept)
  s_loadIds = USEQ_IDS_FILE;
  if (instIds < USEQ_INSTIDS) {
    s_loadIds = oldIdsAreUpstream(io, st, perf) ? USEQ_IDS_UPSTREAM : USEQ_IDS_CONVERTED;
    if (s_loadIds == USEQ_IDS_CONVERTED) remapOldIds(st);
  }
  useq_fix_parts(st);                         // older files: LIVE / TAPE tracks into the LIVE part
  useq_flatten_song_patterns(st);             // SONG patterns: one layer (older files)
  for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)   // test version: its TAPE notes into the TAPEs
    if (tapeCfgTrack[l] != USEQ_NONE) useq_tape_move_in(st, tapeCfgTrack[l], l);
  return true;
}

// ============================================================================
//  Import of the old sequencers
// ============================================================================
namespace {

  constexpr uint8_t OLD_TRACKS = 8, OLD_PATTERNS = 32, OLD_CHAINS = 32, OLD_ROWS = 64;
  constexpr uint8_t LIVE_TRACKS = 12, LIVE_LAYERS = 4;
  constexpr int32_t BAR_TICKS = 16 * USEQ_TICKS_PER_STEP;

  // chord table of the old sequencer (sequencer.h: seq.arps)
  const uint8_t kOldArps[6][23] = {
    { 0, 4, 7, 12, 16, 19, 24, 28, 31, 36, 40, 43, 48, 52, 55, 60, 64, 67, 72, 76, 79, 84, 0 },
    { 0, 3, 7, 12, 15, 19, 24, 27, 31, 36, 39, 43, 48, 51, 55, 60, 63, 67, 72, 75, 79, 84, 0 },
    { 0, 4, 7, 10, 12, 16, 19, 22, 24, 28, 31, 34, 36, 40, 43, 46, 48, 52, 55, 58, 60, 64, 0 },
    { 0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 76, 80, 84, 0 },
    { 0, 3, 6, 12, 15, 18, 24, 27, 30, 36, 39, 42, 48, 51, 54, 60, 63, 66, 72, 75, 78, 84, 0 },
    { 0, 4, 7, 11, 12, 16, 19, 23, 24, 28, 31, 35, 36, 40, 43, 47, 48, 52, 55, 59, 60, 64, 0 }
  };

  struct Lsdj {
    int32_t gridSongMode;                           // Live Sequencer: grid mode instead of song mode (-1 unknown)
    int32_t liveSongMode;                           // Live Sequencer: song mode (-1 unknown)
    uint8_t note[OLD_PATTERNS * 16], vel[OLD_PATTERNS * 16];
    uint8_t fxi[OLD_PATTERNS * 16], fxc[OLD_PATTERNS * 16], fxv[OLD_PATTERNS * 16];
    uint8_t chain[OLD_CHAINS * 16], transp[OLD_CHAINS * 16];
    uint8_t song[OLD_TRACKS * OLD_ROWS];
    uint8_t trackType[OLD_TRACKS], instrument[OLD_TRACKS], contentType[OLD_PATTERNS];
    uint8_t chance[OLD_PATTERNS], velVar[OLD_PATTERNS];
    int32_t lenDec, bpm, chordKeys, chordVel, octShift, elementShift, clock;
    int32_t arpStyle, arpSpeed, arpLength, arpMaxNotes, euclid, euclidOffs;
    uint8_t arrType[OLD_TRACKS];
    int32_t chordZoneLo, chordZoneHi, songZoneLo, songZoneOn;
  };

  struct LiveEv {
    uint8_t source, track, layer, type, d1, d2, bar, songPattern;
    uint16_t ms;
  };

  struct Live {
    int32_t bars;
    uint8_t device[LIVE_TRACKS], instrument[LIVE_TRACKS], quant[LIVE_TRACKS], velocity[LIVE_TRACKS], mutes[LIVE_TRACKS];
    int32_t arpEnabled, arpAmount, arpOctaves, arpSource, arpMode, arpLength, arpSwing, arpLatch, arpRepeat, arpFreerun, arpVel;
    Vec<LiveEv> pattern, song;
    uint8_t grid[64][LIVE_TRACKS];         // layer bits per grid row
    uint8_t gridRows;
    uint8_t layerCount[LIVE_TRACKS];       // layers in use (the grid ignores the others)
  };

  USEQ_FLASHMEM char* readFile(UseqFileIO& io, uint8_t perf, const char* name, uint32_t& size) {
    char path[56];
    perfPath(path, sizeof(path), perf, name);
    if (!io.exists(path)) return nullptr;
    return io.readAll(path, size);
  }

  USEQ_FLASHMEM bool readBytes(UseqFileIO& io, uint8_t perf, const char* file, const char* key, uint8_t* out, int n) {
    uint32_t sz;
    char* b = readFile(io, perf, file, sz);
    if (!b) return false;
    const int got = jbytes(b, b + sz, key, out, n);
    useq_free(b);
    return got > 0;
  }

  USEQ_FLASHMEM bool readHex(UseqFileIO& io, uint8_t perf, const char* file, uint8_t* out, int n) {
    uint32_t sz;
    char* b = readFile(io, perf, file, sz);
    if (!b) return false;
    const char* p = jfind(b, b + sz, PSTR("fx"));
    bool ok = false;
    if (p && *p == '"') {
      p++;
      int i = 0;
      while (i < n && p + 1 < b + sz && p[0] != '"' && p[1] != '"') {
        out[i++] = (uint8_t)((hexNib(p[0]) << 4) | hexNib(p[1]));
        p += 2;
      }
      ok = i == n;
    }
    useq_free(b);
    return ok;
  }

  USEQ_FLASHMEM uint8_t liveQuant(uint8_t denom) {
    switch (denom) {
    case 4:  return USEQ_Q_4;
    case 8:  return USEQ_Q_8;
    case 12: return USEQ_Q_8T;
    case 16: return USEQ_Q_16;
    case 24: return USEQ_Q_16T;
    case 32: return USEQ_Q_32;
    case 64: return USEQ_Q_64;
    default: return USEQ_Q_OFF;
    }
  }

  USEQ_FLASHMEM uint8_t liveRate(int32_t perBar) {
    switch (perBar) {
    case 4:  return USEQ_Q_4;
    case 8:  return USEQ_Q_8;
    case 12: return USEQ_Q_8T;
    case 24: return USEQ_Q_16T;
    case 32: return USEQ_Q_32;
    case 64: return USEQ_Q_64;
    default: return USEQ_Q_16;
    }
  }

  // chunk file events
  USEQ_FLASHMEM void readChunk(UseqFileIO& io, uint8_t perf, const char* name, Vec<LiveEv>& out, uint8_t songPattern,
    bool songChunk = false) {
    uint32_t sz;
    char* b = readFile(io, perf, name, sz);
    if (!b) return;
    const char* e = b + sz;
    const int32_t n = jintKey(b, e, PSTR("number_of_events"), 0);
    for (int32_t i = 0; i < n; i++) {
      char key[16];
      snprintf(key, sizeof(key), PSTR("%ld"), (long)i);
      const char* o = jfind(b, e, key);
      if (!o || *o != '{') continue;
      const char* oe = jend(o, e);
      LiveEv ev;
      ev.source = (uint8_t)jintKey(o, oe, PSTR("source"), 1);
      ev.ms = (uint16_t)jintKey(o, oe, PSTR("patternMs"), 0);
      ev.bar = (uint8_t)jintKey(o, oe, PSTR("patternNumber"), 0);
      ev.track = (uint8_t)jintKey(o, oe, PSTR("track"), 0);
      ev.layer = (uint8_t)jintKey(o, oe, PSTR("layer"), 0);
      ev.type = (uint8_t)jintKey(o, oe, PSTR("event"), 0);
      ev.d1 = (uint8_t)jintKey(o, oe, PSTR("note_in"), 0);
      ev.d2 = (uint8_t)jintKey(o, oe, PSTR("note_in_velocity"), 0);
      ev.songPattern = songPattern;
      // Pattern chunks also hold song events (source 0 = EVENT_SONG): the
      // Live Sequencer copies the song events of the playing song pattern into
      // its event list, plays them once and drops them; saving at that moment
      // writes them into the pattern chunks too. They are duplicates of the
      // song chunks' events and no part of the loop: imported, they would
      // repeat every pass (e.g. layer mutes that undo the song's mutes).
      if (!songChunk && ev.source == 0) continue;
      // song chunks of older performances stored layer mutes the old way:
      // note_in = layer, velocity 0 = mute / 1 = unmute (dexed_sd.cpp
      // convert_old_layer_mute_event): converted to CC 102 / 103 + layer
      if (songChunk && (ev.type & 0xF0) == 0xB0 && ev.d2 <= 1 && ev.d1 < LIVE_LAYERS) {
        const uint8_t layer = ev.d1;
        ev.d1 = ev.d2 == 0 ? 102 : 103;
        ev.d2 = layer;
      }
      out.push(ev);
    }
    useq_free(b);
  }

  // one note-on waiting for its note-off; firstOff = earliest note-off that
  // had no note-on before it (belongs to a note that wraps over the loop end)
  struct Open { bool used; uint32_t idx; int32_t start; int32_t firstOff; };

  // Live Sequencer events -> new events (ticks), pairs note-on / note-off.
  // tickOf: absolute tick of an event; wrap: pattern length in ticks (0 = no wrap)
  USEQ_FLASHMEM void convertLive(const LiveEv* ev, uint32_t count, uint8_t track, bool song, int32_t bars,
    float bpm, int32_t wrap, Vec<UseqNote>& out, Vec<int32_t>& outTick) {
    const float barMs = 240000.0f / (bpm > 0 ? bpm : 120.0f);
    auto tickOf = [&](const LiveEv& e) {
      int32_t inBar = (int32_t)((float)e.ms * BAR_TICKS / barMs + 0.5f);
      if (inBar >= BAR_TICKS) inBar = BAR_TICKS - 1;
      const int32_t bar = song ? (int32_t)e.songPattern * bars + e.bar : e.bar;
      return bar * BAR_TICKS + inBar;
      };
    // the events of this track in time order (stable)
    Vec<uint32_t> order;
    for (uint32_t i = 0; i < count; i++) if (ev[i].track == track) order.push(i);
    for (uint32_t i = 1; i < order.n; i++) {          // insertion sort, lists are nearly sorted
      const uint32_t v = order.d[i];
      const int32_t tv = tickOf(ev[v]);
      uint32_t j = i;
      while (j > 0 && tickOf(ev[order.d[j - 1]]) > tv) { order.d[j] = order.d[j - 1]; j--; }
      order.d[j] = v;
    }
    // one waiting note-on per layer and note (on the heap, not the stack)
    Open(*open)[128] = (Open(*)[128])useq_malloc(sizeof(Open) * LIVE_LAYERS * 128);
    if (!open) return;
    memset(open, 0, sizeof(Open) * LIVE_LAYERS * 128);
    for (uint8_t l = 0; l < LIVE_LAYERS; l++) for (uint8_t n = 0; n < 128; n++) open[l][n].firstOff = -1;
    uint8_t muteMask = 0;
    for (uint32_t k = 0; k < order.n; k++) {
      const LiveEv& e = ev[order.d[k]];
      const int32_t t = tickOf(e);
      const uint8_t layer = e.layer < LIVE_LAYERS ? e.layer : 0;
      const uint8_t type = e.type & 0xF0;
      if (type == 0x90 && e.d2 > 0) {                   // note on
        Open& o = open[layer][e.d1 & 0x7F];
        if (o.used) {                                     // retrigger: close the old one
          int32_t len = t - o.start;
          out.d[o.idx].len = (uint16_t)(len < 1 ? 1 : (len > 32000 ? 32000 : len));
        }
        o.used = true;
        o.idx = out.n;
        o.start = t;
        out.push(useq_make_note(0, 0, e.d1 & 0x7F, e.d2 & 0x7F, USEQ_TICKS_PER_STEP, layer));
        outTick.push(t);
      }
      else if (type == 0x80 || type == 0x90) {        // note off
        Open& o = open[layer][e.d1 & 0x7F];
        if (!o.used) {
          if (o.firstOff < 0) o.firstOff = t;           // note-off of a note that wraps
          continue;
        }
        int32_t len = t - o.start;
        if (len <= 0 && wrap) len += wrap;
        out.d[o.idx].len = (uint16_t)(len < 1 ? 1 : (len > 32000 ? 32000 : len));
        o.used = false;
      }
      else if (type == 0xB0) {
        if (e.d1 == 102 || e.d1 == 103) {               // layer mute automation: the layer is in the value
          if (song) continue;                           // song mutes become song automation (see import)
          const uint8_t ml = e.d2 & 3;
          if (e.d1 == 102) muteMask |= (uint8_t)(1 << ml);
          else muteMask &= (uint8_t)~(1 << ml);
          out.push(useq_make_note(0, 0, USEQ_AUTO_LAYER_MUTES, muteMask, 0, 0, USEQ_KIND_AUTOMATION));
        }
        else {
          out.push(useq_make_note(0, 0, e.d1 & 0x7F, e.d2 & 0x7F, 0, layer, USEQ_KIND_CC));
        }
        outTick.push(t);
      }
      else if (type == 0xE0) {
        out.push(useq_make_pitchbend(0, 0, (int16_t)(((e.d2 & 0x7F) << 7) | (e.d1 & 0x7F)) - 8192, layer));
        outTick.push(t);
      }
      else if (type == 0xD0) {
        out.push(useq_make_note(0, 0, 0, e.d1 & 0x7F, 0, layer, USEQ_KIND_CHAN_PRESSURE));
        outTick.push(t);
      }
    }
    // notes still open: closed by a note-off at the loop start (wrap)
    if (wrap) {
      for (uint8_t l = 0; l < LIVE_LAYERS; l++)
        for (uint8_t n = 0; n < 128; n++) {
          const Open& o = open[l][n];
          if (!o.used || o.firstOff < 0) continue;
          const int32_t len = o.firstOff + wrap - o.start;
          out.d[o.idx].len = (uint16_t)(len < 1 ? 1 : (len > 32000 ? 32000 : len));
        }
    }
    useq_free(open);
  }

  // song length in steps (rows until the first empty one)
  USEQ_FLASHMEM uint32_t songSteps(const UseqStore& st, uint16_t& rows) {
    uint32_t total = 0;
    rows = 0;
    for (uint16_t r = 0; r < USEQ_SONG_ROWS; r++) {
      uint32_t rl = 0;
      bool any = false;
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
        const uint8_t c = st.songCell((uint8_t)r, t);
        if (c == USEQ_NONE) continue;
        any = true;
        uint32_t cl = 0;
        for (uint8_t s = 0; s < st.chainLength(c); s++) {
          const UseqChainSlot& x = st.chain(c).slot[s];
          cl += (uint32_t)st.header(x.pattern).length * (x.repeat + 1);
        }
        if (cl > rl) rl = cl;
      }
      if (!any) break;
      total += rl;
      rows++;
    }
    return total;
  }

}  // namespace

USEQ_FLASHMEM bool useq_performance_name(UseqFileIO& io, uint8_t perf, char* out, uint8_t max) {
  out[0] = 0;
  if (max < 2) return false;
  uint32_t sz;
  char* b = readFile(io, perf, PSTR("sequencer.json"), sz);
  if (!b) return false;
  const char* e = b + sz;
  const char* p = jfind(b, e, PSTR("seq_name"));
  uint8_t n = 0;
  if (p && *p == '[') {                              // saved as an array of character codes
    p++;
    int32_t v;
    while (n < max - 1) {
      while (p < e && (isWs(*p) || *p == ',')) p++;
      if (p >= e || *p == ']' || !jint(p, e, v) || v <= 0) break;
      out[n++] = (v >= 32 && v < 127) ? (char)v : ' ';
    }
  }
  else if (p && *p == '"') {                       // or as a string
    p++;
    while (n < max - 1 && p < e && *p != '"') out[n++] = *p++;
  }
  while (n > 0 && out[n - 1] == ' ') n--;            // trailing blanks
  out[n] = 0;
  useq_free(b);
  return n > 0;
}

USEQ_FLASHMEM bool useq_import_old(UseqFileIO& io, UseqStore& st, uint8_t perf, UseqImportReport& rep) {
  rep = UseqImportReport();
  if (!st.isReady()) return false;

  Lsdj* L = (Lsdj*)useq_malloc(sizeof(Lsdj));
  Live* V = new (useq_malloc(sizeof(Live))) Live();
  if (!L || !V) { useq_free(L); return false; }

  // ---------------------------------------------------------------- LSDJ ---
  memset(L, 0, sizeof(Lsdj));
  L->liveSongMode = -1;                                // unknown until a file says it
  memset(L->chain, 99, sizeof(L->chain));
  memset(L->song, 99, sizeof(L->song));
  memset(L->fxi, 0xFF, sizeof(L->fxi));
  for (auto& c : L->chance) c = 100;
  readBytes(io, perf, PSTR("patterns.json"), PSTR("seq_data"), L->note, sizeof(L->note));
  readBytes(io, perf, PSTR("velocity.json"), PSTR("seq_velocity"), L->vel, sizeof(L->vel));
  readBytes(io, perf, PSTR("chain.json"), "c", L->chain, sizeof(L->chain));
  readBytes(io, perf, PSTR("transp.json"), "t", L->transp, sizeof(L->transp));
  const bool hasSong = readBytes(io, perf, PSTR("song.json"), "s", L->song, sizeof(L->song));
  readHex(io, perf, PSTR("fx_inst.json"), L->fxi, sizeof(L->fxi));
  readHex(io, perf, PSTR("fx_cmd.json"), L->fxc, sizeof(L->fxc));
  readHex(io, perf, PSTR("fx_val.json"), L->fxv, sizeof(L->fxv));
  L->bpm = 0;
  {
    uint32_t sz;
    char* b = readFile(io, perf, PSTR("sequencer.json"), sz);
    if (b) {
      const char* e = b + sz;
      jbytes(b, e, PSTR("track_type"), L->trackType, OLD_TRACKS);
      jbytes(b, e, PSTR("seq_inst_dexed"), L->instrument, OLD_TRACKS);
      jbytes(b, e, PSTR("content_type"), L->contentType, OLD_PATTERNS);
      if (jbytes(b, e, PSTR("chance"), L->chance, OLD_PATTERNS) > 0)
        for (auto& c : L->chance) if (c == 0) c = 100;   // 0 means "not set" in old files
      jbytes(b, e, PSTR("vel_variation"), L->velVar, OLD_PATTERNS);
      L->lenDec = jintKey(b, e, PSTR("pattern_len_dec"), 0);
      L->bpm = jintKey(b, e, PSTR("seq_bpm"), 0);
      if (L->bpm <= 0) {                              // older files: the step time
        const int32_t tms = jintKey(b, e, PSTR("seq_tempo_ms"), 0);
        if (tms > 0) L->bpm = (int32_t)(15000000L / tms);   // tempo_ms = 60000000 / bpm / 4 (a 1/16 in us)
      }
      L->clock = jintKey(b, e, PSTR("clock"), 0);
      L->gridSongMode = jintKey(b, e, PSTR("grid_song_mode"), -1);   // -1: not in the file
      L->liveSongMode = jintKey(b, e, PSTR("isSongMode"), -1);
      L->chordKeys = jintKey(b, e, PSTR("chord_key_ammount"), 4);
      L->chordVel = jintKey(b, e, PSTR("seq_chord_vel"), 60);
      L->octShift = jintKey(b, e, PSTR("seq_oct_shift"), 0);
      L->elementShift = jintKey(b, e, PSTR("seq_element_shift"), 0);
      L->arpStyle = jintKey(b, e, PSTR("arp_style"), 0);
      L->arpSpeed = jintKey(b, e, PSTR("arp_speed"), 0);
      L->arpLength = jintKey(b, e, PSTR("arp_length"), 0);
      L->arpMaxNotes = jintKey(b, e, PSTR("arp_num_notes_max"), 0);
      L->euclid = jintKey(b, e, PSTR("euclidean_active"), 0);
      L->euclidOffs = jintKey(b, e, PSTR("euclidean_offset"), 0);
      jbytes(b, e, PSTR("arr_type"), L->arrType, OLD_TRACKS);
      L->chordZoneLo = jintKey(b, e, PSTR("chord_zone_start"), 0);
      L->chordZoneHi = jintKey(b, e, PSTR("chord_zone_end"), jintKey(b, e, PSTR("arr_split_note"), 0));
      L->songZoneLo = jintKey(b, e, PSTR("song_zone_start"), 48);
      L->songZoneOn = jintKey(b, e, PSTR("song_zone_active"), 0);
      useq_free(b);
    }
  }
  bool lsdjUsed[OLD_TRACKS] = { false };
  if (hasSong) {
    for (uint8_t t = 0; t < OLD_TRACKS; t++)
      for (uint8_t r = 0; r < OLD_ROWS; r++) {
        const uint8_t c = L->song[t * OLD_ROWS + r];
        if (c < OLD_CHAINS && L->chain[c * 16] < OLD_PATTERNS) lsdjUsed[t] = true;
      }
  }
  for (uint8_t t = 0; t < OLD_TRACKS; t++) rep.lsdjFound |= lsdjUsed[t];

  // ------------------------------------------------------- Live Sequencer ---
  {
    uint32_t sz;
    char* b = readFile(io, perf, PSTR("liveseq.json"), sz);
    if (b) {
      const char* e = b + sz;
      V->bars = jintKey(b, e, PSTR("num_bars"), 4);
      if (L->liveSongMode < 0) L->liveSongMode = jintKey(b, e, PSTR("isSongMode"), -1);   // also here in some versions
      if (V->bars < 1 || V->bars > 8) V->bars = 4;
      if (jintKey(b, e, PSTR("hasTrackInstruments"), 0)) {
        jbytes(b, e, PSTR("device"), V->device, LIVE_TRACKS);
        jbytes(b, e, PSTR("instrument"), V->instrument, LIVE_TRACKS);
      }
      else {
        // older performances: the Live Sequencer takes its instruments from the
        // LSDJ sequencer settings (livesequencer.cpp loadOldTrackInstruments)
        static const uint8_t oldIns[6] = { 1, 2, 3, 4, 5, 6 };   // DX1 DX2 EP MS1 MS2 BRD (live ids)
        for (uint8_t t = 0; t < LIVE_TRACKS; t++) {
          V->device[t] = 0;
          V->instrument[t] = 0;                                  // default: drums
          if (t < OLD_TRACKS && L->trackType[t] == 1 && L->instrument[t] < 6) V->instrument[t] = oldIns[L->instrument[t]];
        }
      }
      jbytes(b, e, PSTR("quant_denom"), V->quant, LIVE_TRACKS);
      jbytes(b, e, PSTR("velocity"), V->velocity, LIVE_TRACKS);
      jbytes(b, e, PSTR("layer_mutes"), V->mutes, LIVE_TRACKS);
      memset(V->layerCount, LIVE_LAYERS, sizeof(V->layerCount));
      jbytes(b, e, PSTR("layer_count"), V->layerCount, LIVE_TRACKS);
      V->arpEnabled = jintKey(b, e, PSTR("arpEnabled"), 0);
      V->arpAmount = jintKey(b, e, PSTR("arpAmount"), 16);
      V->arpOctaves = jintKey(b, e, PSTR("arpOctaves"), 1);
      V->arpSource = jintKey(b, e, PSTR("arpSource"), 0);
      V->arpMode = jintKey(b, e, PSTR("arpMode"), 0);
      V->arpLength = jintKey(b, e, PSTR("arpLength"), 50);
      V->arpSwing = jintKey(b, e, PSTR("arpSwing"), 0);
      V->arpLatch = jintKey(b, e, PSTR("arpLatch"), 0);
      V->arpRepeat = jintKey(b, e, PSTR("arpNoteRepeat"), 0);
      V->arpFreerun = jintKey(b, e, PSTR("arpFreerun"), 0);
      V->arpVel = jintKey(b, e, PSTR("arpVelocity"), 0);
      const int32_t numPattern = jintKey(b, e, PSTR("num_pattern_events"), 0);
      const int32_t lastSong = jintKey(b, e, PSTR("last_song_pattern"), -1);
      int32_t chunk = jintKey(b, e, PSTR("chunk_size"), 50);
      if (chunk < 1) chunk = 50;
      uint8_t songEvents[256] = { 0 };
      int32_t songCounts[256] = { 0 };
      {
        const char* p = jfind(b, e, PSTR("song_pattern_events"));
        if (p && *p == '[') {
          p++;
          for (int i = 0; i < 256; i++) {
            int32_t v;
            while (p < e && (isWs(*p) || *p == ',')) p++;
            if (p >= e || *p == ']' || !jint(p, e, v)) break;
            songCounts[i] = v;
            songEvents[i] = 1;
          }
        }
      }
      useq_free(b);
      char name[40];
      for (int32_t c = 0; c * chunk < numPattern; c++) {
        snprintf(name, sizeof(name), PSTR("liveseq_pattern%03ld.json"), (long)c);
        readChunk(io, perf, name, V->pattern, 0);
      }
      for (int32_t sp = 0; sp <= lastSong && sp < 256; sp++) {
        if (!songEvents[sp]) continue;
        for (int32_t c = 0; c * chunk < songCounts[sp]; c++) {
          snprintf(name, sizeof(name), PSTR("liveseq_song%03ld_%03ld.json"), (long)sp, (long)c);
          readChunk(io, perf, name, V->song, (uint8_t)sp, true);
        }
      }
      rep.liveFound = true;
    }
    // grid song
    V->gridRows = 0;
    memset(V->grid, 0, sizeof(V->grid));
    for (uint8_t t = 0; t < LIVE_TRACKS; t++) {
      char name[24];
      snprintf(name, sizeof(name), PSTR("gridsng%02u.json"), t + 1);
      uint32_t sz2;
      char* g = readFile(io, perf, name, sz2);
      if (!g) continue;
      const char* e = g + sz2;
      const char* p = jfind(g, e, PSTR("steps"));
      if (p && *p == '[') {
        p++;
        uint8_t row = 0;
        while (p < e && row < 64) {
          while (p < e && (isWs(*p) || *p == ',')) p++;
          if (p >= e || *p != '[') break;
          const char* ae = jend(p, e);
          p++;
          uint8_t bits = 0;
          for (uint8_t l = 0; l < LIVE_LAYERS; l++) {
            int32_t v;
            if (!jint(p, ae, v)) break;
            if (v) bits |= (uint8_t)(1 << l);
          }
          // layers from layer_count on are cleared when loading
          // (livesequencer.cpp sanitizeGridSongSteps)
          const uint8_t lc = V->layerCount[t];
          if (lc < LIVE_LAYERS) bits &= (uint8_t)((1 << lc) - 1);
          V->grid[row][t] = bits;
          if (bits && row + 1 > V->gridRows) V->gridRows = row + 1;
          p = ae;
          row++;
        }
      }
      useq_free(g);
    }
  }
  bool livePat[LIVE_TRACKS] = { false }, liveTape[LIVE_TRACKS] = { false };
  for (uint32_t i = 0; i < V->pattern.n; i++) if (V->pattern.d[i].track < LIVE_TRACKS) livePat[V->pattern.d[i].track] = true;
  // song events: notes / controllers make a TAPE track; mute automation does not
  bool liveSongMutes[LIVE_TRACKS] = { false };
  for (uint32_t i = 0; i < V->song.n; i++) {
    const LiveEv& ev = V->song.d[i];
    if (ev.track >= LIVE_TRACKS) continue;
    if ((ev.type & 0xF0) == 0xB0 && (ev.d1 == 102 || ev.d1 == 103)) liveSongMutes[ev.track] = true;
    else liveTape[ev.track] = true;
  }
  for (uint8_t r = 0; r < V->gridRows; r++)
    for (uint8_t t = 0; t < LIVE_TRACKS; t++) if (V->grid[r][t] && livePat[t]) rep.liveFound = true;
  // The Live Sequencer has two song modes (livesequencer.cpp): GRID (the grid
  // alone decides which pattern layers play, song events are not loaded) or
  // SONG (4 linear song layers with notes and mute automation). Only the mode
  // the performance uses is imported.
  // A performance holds either a grid song or a song. The mode flag
  // (sequencer.json grid_song_mode) is missing in many performances, so the
  // data decides: a grid with entries for tracks that have pattern events is
  // a grid song; otherwise song recordings (notes: TAPE tracks) and mute
  // automation make a song.
  // The flags of sequencer.json decide (grid_song_mode, isSongMode); where
  // they are missing, the data does: grid entries = grid song.
  bool gridData = false;
  for (uint8_t r = 0; r < V->gridRows && !gridData; r++)
    for (uint8_t t = 0; t < LIVE_TRACKS; t++) if (V->grid[r][t] && livePat[t]) { gridData = true; break; }
  const bool gridMode = L->gridSongMode > 0 ? V->gridRows > 0
    : (L->gridSongMode == 0 ? false : gridData);
  if (gridMode)
    for (uint8_t t = 0; t < LIVE_TRACKS; t++) {
      if (liveTape[t] || liveSongMutes[t]) rep.skipped++;   // song recordings: not played in grid mode
      liveTape[t] = false;
      liveSongMutes[t] = false;
    }

  if (!rep.lsdjFound && V->pattern.n == 0 && V->song.n == 0) {
    V->~Live();
    useq_free(V);
    useq_free(L);
    return false;                                      // nothing to import
  }

  // ---------------------------------------------------- smart track list ---
  // indexed by the new track: LSDJ into the SONG part (tracks 1-12), the
  // Live Sequencer into the LIVE part (tracks 13-24): patterns, then tapes
  struct Src { uint8_t kind, track; };                  // 0 LSDJ, 1 live pattern, 2 live tape, 0xFF free
  Src src[USEQ_NUM_TRACKS];
  for (auto& x : src) x = { 0xFF, 0 };
  const uint8_t ns = USEQ_NUM_TRACKS;
  {
    uint8_t si = 0, li = USEQ_LIVE_FIRST;
    for (uint8_t t = 0; t < OLD_TRACKS; t++)
      if (lsdjUsed[t]) { if (si < USEQ_SONG_TRACKS) src[si++] = { 0, t }; else rep.skipped++; }
    // the Live Sequencer's 12 tracks 1:1 to the 12 LIVE tracks (13-24): each
    // keeps its instrument, settings and 4 layers; its song recordings go to
    // the song track (TAPE1-4 = the old song layers), see below
    (void)li;
    if (V->pattern.n || V->song.n)
      for (uint8_t t = 0; t < LIVE_TRACKS; t++) src[USEQ_LIVE_FIRST + t] = { 1, t };
  }

  st.clearAll();
  // (the old song recordings go to the LIVE tracks' tapes, as before: they
  // play with their own track's instrument, TAPE1-4 only mute them)
  useq_tape_cfg_reset();
  const float bpm = L->bpm > 0 ? (float)L->bpm : 120.0f;
  rep.bpm = L->bpm > 0 ? (float)L->bpm : 0;
  rep.clock = (uint8_t)(L->clock >= 0 && L->clock <= 2 ? L->clock : 0);   // old: 0 internal, 1 slave, 2 master

  // ------------------------------------------------------- LSDJ patterns ---
  // Each old track keeps its own chains and patterns. The first track that
  // uses an old chain / pattern keeps its number (0..31); every other track
  // that uses the same number gets its own copy (numbers from 32 on), so the
  // tracks stay independent as they were. A pattern is converted for the
  // TYPE OF THE TRACK that plays it (0 drum, 1 instrument, 2 chord, 3 arp),
  // like the old engine does.
  // LSDJ patterns: 16 steps, shortened by the global pattern_len_dec
  const int32_t lenSteps = 16 - (L->lenDec > 0 && L->lenDec < 16 ? L->lenDec : 0);
  Vec<UseqNote> buf;
  const int16_t octTr = (int16_t)(L->octShift * 12);
  const uint8_t es = (uint8_t)(L->elementShift >= 0 && L->elementShift < 22 ? L->elementShift : 0);
  const uint8_t chordKeys = (uint8_t)(L->chordKeys >= 1 && L->chordKeys <= 22 ? L->chordKeys : 4);
  const uint8_t chordVel = (uint8_t)(L->chordVel >= 1 && L->chordVel <= 127 ? L->chordVel : 80);
  auto clampNote = [](int16_t n) { return (uint8_t)(n < 0 ? 0 : (n > 127 ? 127 : n)); };

  // old pattern p -> new pattern dst, for a track of type tt
  auto convertPattern = [&](uint8_t p, uint8_t dst, uint8_t tt) {
    buf.clear();
    const uint8_t ct = L->contentType[p];
    uint32_t lastFirst = 0, lastCount = 0;           // events of the previous step (for latch)
    for (uint8_t s = 0; s < 16; s++) {
      const uint8_t n = L->note[p * 16 + s], v = L->vel[p * 16 + s];
      if (n == 130) {                                 // latch: the previous notes go on
        for (uint32_t k = lastFirst; k < lastFirst + lastCount; k++) buf.d[k].len += USEQ_TICKS_PER_STEP;
        continue;
      }
      if (n == 0 || n > 127) { lastCount = 0; continue; }
      lastFirst = buf.n;
      if (tt == 0) {                                  // ---- drum track: one sound per step
        if (v > 209)                                  // pitched drum sample (the old engine: velocity 90)
          buf.push(useq_make_note(s, 0, n, 90, USEQ_TICKS_PER_STEP, 0, USEQ_KIND_PITCHED_DRUM, (uint8_t)(v - 210)));
        else
          buf.push(useq_make_note(s, 0, n, (uint8_t)(v >= 1 && v <= 127 ? v : 100), USEQ_TICKS_PER_STEP));
      }
      else if (tt == 4) {                             // ---- sliced drums track: the slice notes
        buf.push(useq_make_note(s, 0, n, (uint8_t)(v >= 1 && v <= 127 ? v : 100), USEQ_TICKS_PER_STEP));
      }
      else if (tt == 2) {                           // ---- chord track: every note is a chord
        const uint8_t type = (v >= 200 && v <= 205) ? (uint8_t)(v - 200) : 0;
        const int16_t root = (int16_t)n + octTr;
        if (es == 0 && chordKeys <= 8) {
          buf.push(useq_make_note(s, 0, clampNote(root), chordVel, USEQ_TICKS_PER_STEP, 0, USEQ_KIND_CHORD,
            useq_chord_aux(type, chordKeys)));
        }
        else {                                      // inversion / big chord: the notes themselves
          for (uint8_t x = es; x < es + chordKeys && x < 22; x++)
            buf.push(useq_make_note(s, 0, clampNote(root + kOldArps[type][x]), chordVel, USEQ_TICKS_PER_STEP));
        }
      }
      else if (tt == 3) {                           // ---- arp track: the chord feeds the arp
        const uint8_t type = (v >= 200 && v <= 205) ? (uint8_t)(v - 200) : 0;
        uint8_t cnt = (uint8_t)(L->arpLength > 0 ? L->arpLength : chordKeys);
        if (cnt > 8) cnt = 8;
        buf.push(useq_make_note(s, 0, clampNote((int16_t)n + octTr), chordVel, USEQ_TICKS_PER_STEP, 0,
          USEQ_KIND_CHORD, useq_chord_aux(type, cnt)));
      }
      else {                                        // ---- instrument track
        buf.push(useq_make_note(s, 0, n, (uint8_t)(v >= 1 && v <= 127 ? v : 100), USEQ_TICKS_PER_STEP));
      }
      lastCount = buf.n - lastFirst;
    }
    if (tt == 3) {                                    // arp chords run until the next arp note
      for (uint32_t k = 0; k < buf.n; k++) {
        uint8_t next = (uint8_t)lenSteps;
        for (uint32_t j = k + 1; j < buf.n; j++) if (buf.d[j].step > buf.d[k].step) { next = buf.d[j].step; break; }
        if (next > buf.d[k].step) buf.d[k].len = (uint16_t)((next - buf.d[k].step) * USEQ_TICKS_PER_STEP);
      }
    }
    st.replaceNotes(dst, buf.d, (uint16_t)buf.n);
    for (uint8_t s = 0; s < 16; s++) {
      const uint8_t cmd = L->fxc[p * 16 + s];
      if (cmd != USEQ_FX_NONE && cmd < USEQ_FX_INS) st.addFx(dst, s, cmd, L->fxv[p * 16 + s]);
      if (L->fxi[p * 16 + s] != 0xFF) st.addFx(dst, s, USEQ_FX_INS, useq_dest_from_old_instrument(L->fxi[p * 16 + s]));
    }
    UseqPatternHeader& h = st.header(dst);
    h.length = (uint8_t)lenSteps;
    // the content type: the old pattern's own (0 drum, 1 instrument, 2 chord / arp,
    // 3 slices), as the old editors used it; else the track type's
    static const uint8_t kOldCt[4] = { USEQ_VIEW_DRUM, USEQ_VIEW_INST, USEQ_VIEW_CHORD, USEQ_VIEW_SLICE };
    h.viewHint = ct < 4 ? kOldCt[ct]
      : (tt == 0 ? USEQ_VIEW_DRUM : (tt == 4 ? USEQ_VIEW_SLICE : (tt >= 2 ? USEQ_VIEW_CHORD : USEQ_VIEW_INST)));
    h.chance = L->chance[p] > 100 ? 100 : L->chance[p];
    h.velVar = L->velVar[p];
    st.touch(dst);
    rep.patterns++;
    rep.events += buf.n;
    };

  uint8_t patOwner[OLD_PATTERNS], chainOwner[OLD_CHAINS];
  memset(patOwner, 0xFF, sizeof(patOwner));
  memset(chainOwner, 0xFF, sizeof(chainOwner));
  uint16_t nextPat = OLD_PATTERNS, nextChain = OLD_CHAINS;   // numbers for copies
  for (uint8_t nt = 0; nt < ns; nt++) {
    if (src[nt].kind != 0) continue;
    const uint8_t ot = src[nt].track;
    // track types: 0 drum, 1 instrument, 2 chord, 3 arp, 4 sliced drums
    const uint8_t tt = L->trackType[ot] <= 4 ? L->trackType[ot] : 1;
    uint8_t myPat[OLD_PATTERNS], myChain[OLD_CHAINS];   // old -> new, for this track
    memset(myPat, 0xFF, sizeof(myPat));
    memset(myChain, 0xFF, sizeof(myChain));
    for (uint8_t r = 0; r < OLD_ROWS; r++) {
      const uint8_t c = L->song[ot * OLD_ROWS + r];
      if (c >= OLD_CHAINS || L->chain[c * 16] >= OLD_PATTERNS) continue;
      if (myChain[c] == 0xFF) {
        uint8_t nc = c;
        if (chainOwner[c] == 0xFF) chainOwner[c] = ot;
        else if (chainOwner[c] != ot) {
          if (nextChain >= USEQ_NUM_CHAINS) continue;   // no numbers left
          nc = (uint8_t)nextChain++;
        }
        myChain[c] = nc;
        for (uint8_t s = 0; s < 16; s++) {
          const uint8_t p = L->chain[c * 16 + s];
          if (p >= OLD_PATTERNS) break;
          if (myPat[p] == 0xFF) {
            uint8_t np = p;
            if (patOwner[p] == 0xFF) patOwner[p] = ot;
            else if (patOwner[p] != ot) {
              if (nextPat >= USEQ_USER_PATTERNS) break;  // no numbers left (SONG patterns 00..98)
              np = (uint8_t)nextPat++;
            }
            myPat[p] = np;
            convertPattern(p, np, tt);
          }
          const uint8_t tv = L->transp[c * 16 + s];
          int8_t tr = 0;
          if (tv < OLD_CHAINS) tr = (int8_t)tv;
          else if (tv < OLD_CHAINS * 2) tr = (int8_t)(OLD_CHAINS - (int)tv);
          st.setChainSlot(nc, s, myPat[p], tr);
        }
      }
      if (st.chainLength(myChain[c])) st.setSongCell(r, nt, myChain[c]);
    }
  }

  // ------------------------------------------------- tracks of all sources ---
  uint8_t livePattern[LIVE_TRACKS];
  memset(livePattern, USEQ_NONE, sizeof(livePattern));
  uint8_t newTrackOfLive[LIVE_TRACKS];
  memset(newTrackOfLive, USEQ_NONE, sizeof(newTrackOfLive));
  Vec<int32_t> ticks;
  for (uint8_t nt = 0; nt < ns; nt++) {
    if (src[nt].kind == 0xFF) continue;              // free: the defaults of its part stay
    UseqTrack& trk = st.track(nt);
    trk = UseqTrack();
    trk.channel = (uint8_t)(nt % 16 + 1);
    const uint8_t t = src[nt].track;
    if (src[nt].kind == 0) {                          // ---- LSDJ track
      const uint8_t type = L->trackType[t];
      useq_track_from_dest(trk, type == 0 ? (uint8_t)USEQ_INS_DRUM
        : (type == 4 ? (uint8_t)USEQ_INS_SLICES : useq_dest_from_old_instrument(L->instrument[t])));
      if (type == 2) {                                // chord track: the old global chord settings
        trk.arp.velocity = chordVel;                  // CHORD / ARP VEL = chord velocity
        trk.chordVoices = (uint8_t)(L->chordKeys >= 1 && L->chordKeys <= 8 ? L->chordKeys : 0);   // chord_key_ammount
      }
      if (type == 3) {
        static const uint8_t styles[4] = { USEQ_ARP_UP, USEQ_ARP_DOWN, USEQ_ARP_UPDOWN, USEQ_ARP_RANDOM };
        // the old arp played its "1/32" with 4 notes per step (= 1/64) and its
        // "1/64" with 7 per step (nearest: 1/128, 8 per step)
        static const uint8_t rates[4] = { USEQ_Q_16, USEQ_Q_8, USEQ_Q_64, USEQ_Q_128 };
        trk.arp.enabled = 1;
        trk.arp.mode = styles[L->arpStyle & 3];
        trk.arp.rate = rates[L->arpSpeed & 3];
        trk.arp.steps = (uint8_t)(L->arpLength > 0 && L->arpLength < 64 ? L->arpLength : 0);
        trk.arp.maxNotes = (uint8_t)(L->arpMaxNotes > 0 && L->arpMaxNotes <= 64 ? L->arpMaxNotes : 0);
        // fade out over the max notes for every arp (the old arp_track() did it
        // only for MicroSynth in UP / DOWN, an omission); the velocity comes
        // from the arp chord note (the old chord velocity)
        trk.arp.fade = 1;
        trk.arp.velocity = chordVel;                   // the old chord velocity (seq.chord_vel)
        trk.arp.euclid = L->euclid ? 5 : 0;
        trk.arp.euclidOffs = (uint8_t)(L->euclidOffs & 15);
      }
      trk.harmonize = (uint8_t)(L->arrType[t] < USEQ_HARM_COUNT ? L->arrType[t] : 0);
      rep.lsdjTracks++;                               // song cells: set above
      continue;
    }
    // ---- Live Sequencer track (pattern or tape)
    useq_track_from_dest(trk, useq_dest_from_live(V->device[t], V->instrument[t]));
    trk.quantize = liveQuant(V->quant[t]);
    // velocity level is a percentage (livesequencer.cpp: velocitySetting * 1.27), 0 = as played
    trk.velocity = (uint8_t)(V->velocity[t] == 0 ? 0 : (V->velocity[t] >= 100 ? 127 : (V->velocity[t] * 127 + 50) / 100));
    if (V->velocity[t] && !trk.velocity) trk.velocity = 1;
    trk.layerMute = V->mutes[t] & 0x0F;
    if (V->arpEnabled && V->arpSource == t + 1) {
      trk.arp.enabled = 1;
      trk.arp.mode = (uint8_t)(V->arpMode >= 0 && V->arpMode < USEQ_ARP_COUNT ? V->arpMode : 0);
      trk.arp.rate = liveRate(V->arpAmount);
      trk.arp.octaves = (uint8_t)(V->arpOctaves >= 1 && V->arpOctaves <= 4 ? V->arpOctaves : 1);
      trk.arp.gate = (uint8_t)(V->arpLength >= 5 && V->arpLength <= 200 ? V->arpLength : 50);
      trk.arp.swing = (int8_t)(V->arpSwing >= 0 && V->arpSwing <= 50 ? V->arpSwing : 0);
      trk.arp.latch = (uint8_t)(V->arpLatch != 0);
      trk.arp.noteRepeat = (uint8_t)(V->arpRepeat >= 0 && V->arpRepeat <= 8 ? V->arpRepeat : 0);
      trk.arp.freerun = (uint8_t)(V->arpFreerun != 0);
      // fade on as everywhere: it acts with MAX NOTES, which the Live
      // Sequencer's arp did not have (imported as ALL), so nothing changes
      trk.arp.velocity = (uint8_t)(V->arpVel <= 0 ? 0 : (V->arpVel >= 100 ? 127 : (V->arpVel * 127 + 50) / 100));
    }
    buf.clear();
    ticks.clear();
    trk.mode = USEQ_TRACK_LIVE;
    newTrackOfLive[t] = nt;
    if (livePat[t]) {                                 // the loop: the track's static pattern, 4 layers, 1:1
      const int32_t wrap = V->bars * BAR_TICKS;
      convertLive(V->pattern.d, V->pattern.n, t, false, V->bars, bpm, wrap, buf, ticks);
      const uint8_t p = st.findFreeHiddenPattern();
      if (p != USEQ_NONE) {
        for (uint32_t i = 0; i < buf.n; i++) {
          int32_t tk = ticks.d[i] % wrap;
          buf.d[i].step = (uint8_t)(tk / USEQ_TICKS_PER_STEP);
          buf.d[i].tick = (uint8_t)(tk % USEQ_TICKS_PER_STEP);
        }
        st.replaceNotes(p, buf.d, (uint16_t)(buf.n > USEQ_MAX_NOTES_PER_PATTERN ? USEQ_MAX_NOTES_PER_PATTERN : buf.n));
        st.header(p).length = (uint8_t)(V->bars * 16);
        st.header(p).viewHint = trk.device == USEQ_DEV_INTERNAL && trk.instrument == USEQ_INS_DRUM ? USEQ_VIEW_DRUM : USEQ_VIEW_LIVE;
        st.header(p).flags = USEQ_PAT_LIVE;
        st.touch(p);
        trk.livePattern = p;
        livePattern[t] = p;
        rep.patterns++;
        rep.events += buf.n;
      }
      rep.liveTracks++;
    }
    if (liveTape[t]) {                                // song recordings: the song track, layer = old song layer
      buf.clear();
      ticks.clear();
      convertLive(V->song.d, V->song.n, t, true, V->bars, bpm, 0, buf, ticks);
      const int32_t segTicks = (int32_t)USEQ_TAPE_SEG_STEPS * USEQ_TICKS_PER_STEP;
      for (uint8_t seg = 0; seg < USEQ_TAPE_SEGMENTS; seg++) {
        Vec<UseqNote> part;
        for (uint32_t i = 0; i < buf.n; i++) {
          if (ticks.d[i] / segTicks != seg) continue;
          UseqNote n = buf.d[i];
          const int32_t w = ticks.d[i] % segTicks;
          n.step = (uint8_t)(w / USEQ_TICKS_PER_STEP);
          n.tick = (uint8_t)(w % USEQ_TICKS_PER_STEP);
          part.push(n);
        }
        if (!part.n) continue;
        const uint8_t p = st.tapeEnsureSegment(nt, seg);
        if (p == USEQ_NONE) break;
        st.replaceNotes(p, part.d, (uint16_t)part.n);
        rep.patterns++;
      }
      rep.tapeTracks++;
      rep.events += buf.n;
    }
  }

  // ---------------------------------------------- Live Sequencer song grid ---
  // (the grid and the song mutes are combined below, with the song mutes)
  const bool anyGrid = gridMode;

  // ------------------------------------------ Chord / Song Arranger zones ---
  if (rep.lsdjTracks) {
    UseqSong& sg = st.song();
    if (L->chordZoneHi > L->chordZoneLo && L->chordZoneHi <= 127) {
      sg.chordZoneLo = (uint8_t)L->chordZoneLo;
      sg.chordZoneHi = (uint8_t)L->chordZoneHi;
    }
    if (L->songZoneLo >= 0 && L->songZoneLo <= 117) sg.songZoneLo = (uint8_t)L->songZoneLo;
    sg.songZoneOn = (uint8_t)(L->songZoneOn != 0);
  }

  // ------------------------------------------ Song Arranger (LSDJ song) ---
  if (rep.lsdjTracks) {
    uint32_t sz;
    char* b = readFile(io, perf, PSTR("song_arranger.json"), sz);
    if (b) {
      const char* e = b + sz;
      UseqSong& sg = st.song();
      sg.arranger = (uint8_t)(jintKey(b, e, PSTR("active"), 0) != 0);
      {                                                  // the keys of the parts (song_zone_start + 0..9)
        const int32_t z = jintKey(b, e, PSTR("song_zone_start"), -1);
        if (z >= 0 && z <= 127 - USEQ_SONG_PARTS) sg.songZoneLo = (uint8_t)z;
      }
      sg.partSwitch = jintKey(b, e, PSTR("switch_mode"), 0) ? USEQ_PARTSW_NEXT_ROW : USEQ_PARTSW_PART_END;
      const char* p = jfind(b, e, PSTR("parts"));
      if (p && *p == '[') {
        p++;
        for (uint8_t i = 0; i < USEQ_SONG_PARTS && p < e; i++) {
          while (p < e && *p != '{' && *p != ']') p++;
          if (p >= e || *p == ']') break;
          const char* oe = jend(p, e);
          const int32_t st1 = jintKey(p, oe, PSTR("start_step"), 99), en1 = jintKey(p, oe, PSTR("end_step"), 99);
          const int32_t co1 = jintKey(p, oe, PSTR("continue_step"), 99);   // 1-based in the file, 99 = loop
          UseqSongPart& pt = sg.parts[i];
          if (st1 >= 1 && st1 <= OLD_ROWS && en1 >= st1 && en1 <= OLD_ROWS) {
            pt.startRow = (uint8_t)(st1 - 1);
            pt.endRow = (uint8_t)(en1 - 1);
            pt.contRow = (co1 >= 1 && co1 <= OLD_ROWS) ? (uint8_t)(co1 - 1) : USEQ_NONE;
            pt.color = i;                                // our palette (the file has RGB565)
            const char* nm = jfind(p, oe, PSTR("name"));
            if (nm && *nm == '"') {
              nm++;
              uint8_t k = 0;
              while (k < 8 && nm < oe && *nm != '"') pt.name[k++] = *nm++;
              pt.name[k] = 0;
            }
          }
          p = oe;
        }
      }
      useq_free(b);
    }
  }

  // ------------------------------- Live Sequencer song: grid OR song mode ---
  {
    const float barMs = 240000.0f / (bpm > 0 ? bpm : 120.0f);
    //const uint32_t passTicks = (uint32_t)V->bars * BAR_TICKS;
    uint32_t passes = 0;                               // length of the song in pattern passes
    if (anyGrid) {
      // GRID: the Live Sequencer's song grid, as it was (LIVE tab, SONG view,
      // GRID): rows of the loop length, per LIVE track the layers that play;
      // START..END = the used rows, LOOP on (the old default)
      UseqSong& sg = st.song();
      sg.gridMode = 1;
      sg.gridBars = 0;                               // AUTO: a row = the loop length, as the Live Sequencer
      sg.gridStart = 0;
      sg.gridEnd = (uint8_t)(V->gridRows > 0 ? V->gridRows - 1 : 0);
      sg.gridLoop = 1;
      for (uint8_t r = 0; r < V->gridRows && r < USEQ_GRID_ROWS; r++)
        for (uint8_t t = 0; t < LIVE_TRACKS; t++) sg.grid[r][t] = (uint8_t)(V->grid[r][t] & 0x0F);
      for (uint8_t t = 0; t < LIVE_TRACKS; t++)
        if (newTrackOfLive[t] != USEQ_NONE) st.track(newTrackOfLive[t]).layerMute = 0;   // the grid decides
      rep.events += V->gridRows;
    }
    else {
      // SONG: start mutes (layer_mutes = songStartLayerMutes) and the mute
      // automation of the song layers; the event's track is the Live
      // Sequencer track, mapped to the track it was imported to
      for (uint8_t t = 0; t < LIVE_TRACKS; t++) {
        if (!liveSongMutes[t] || newTrackOfLive[t] == USEQ_NONE) continue;
        const uint8_t nt = newTrackOfLive[t];
        for (uint8_t l = 0; l < LIVE_LAYERS; l++) if ((V->mutes[t] >> l) & 1) st.addSongAuto(0, nt, l, true);
        st.track(nt).layerMute = 0;
      }
      for (uint32_t i = 0; i < V->song.n; i++) {
        const LiveEv& ev = V->song.d[i];
        if ((uint32_t)ev.songPattern + 1 > passes) passes = ev.songPattern + 1u;
        if (ev.track >= LIVE_TRACKS || (ev.type & 0xF0) != 0xB0 || (ev.d1 != 102 && ev.d1 != 103)) continue;
        const uint8_t nt = newTrackOfLive[ev.track];
        if (nt == USEQ_NONE) continue;
        int32_t inBar = (int32_t)((float)ev.ms * BAR_TICKS / barMs + 0.5f);
        if (inBar >= BAR_TICKS) inBar = BAR_TICKS - 1;
        const uint32_t tick = (uint32_t)(((int32_t)ev.songPattern * V->bars + ev.bar) * BAR_TICKS + inBar);
        // recorded in song layer ev.layer: it belongs to TAPE1-4 (muted with it)
        if (st.addSongAuto(tick, nt, ev.d2 & 3, ev.d1 == 102, (uint8_t)((ev.layer & 3) + 1))) rep.events++;
      }
    }
    // exact song length (the pass length without song grid)
    if (passes && !anyGrid) {
      const uint32_t steps = passes * (uint32_t)V->bars * 16;
      st.song().freeLen = (uint16_t)(steps > 65535 ? 65535 : steps);
    }
  }

  // The Live Sequencer played its song recordings only in SONG mode (its
  // event list took the song events of the playing song pattern only then);
  // after loading it was in pattern mode: the loops alone. dexed_sd.cpp saved
  // isSongMode only with song layers and loaded a missing key as false
  // (pattern mode). Unless it says SONG, the recordings are kept but
  // TAPE1-4 (their song layers) start muted, so the project sounds as the
  // old Live Sequencer did; unmuting TAPE1-4 plays them.
  if (!anyGrid && rep.tapeTracks > 0 && L->liveSongMode != 1) st.song().tapeMute = 0x0F;

  // tapes and song automation need a song that is long enough: repeat the last row
  uint32_t tapeSteps = st.songAutoEnd() / USEQ_TICKS_PER_STEP + 1;
  if (!st.songAutoCount()) tapeSteps = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) if (st.tapeLengthSteps(t) > tapeSteps) tapeSteps = st.tapeLengthSteps(t);
  uint16_t rows = 0;
  if (tapeSteps && songSteps(st, rows) > 0) {
    while (songSteps(st, rows) < tapeSteps && rows > 0 && rows < USEQ_SONG_ROWS)
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) st.setSongCell((uint8_t)rows, t, st.songCell((uint8_t)(rows - 1), t));
  }

  V->~Live();
  useq_free(V);
  useq_free(L);
  return rep.lsdjTracks + rep.liveTracks + rep.tapeTracks > 0;
}
