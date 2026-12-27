/*
   MicroDexed-touch synth plugins from amyx's DSP slot plugins
   (github.com/hjanetzek/amyx, third-party/Synth_AMYX, MIT;
   port/PLUGIN_PLAN_RINGS.md): one generic adapter turns an
   amyx_dsp_plugin_t (amyx API 6..8) into an mdt_plugin_desc, with a small
   MDT-side configuration per plugin (name, the parameters MDT shows with
   their scaling, fixed settings, a CC map).

   The parameters (amyx API 8, param_info): an MDT parameter's name is
   amyx's short label (else its label) unless the configuration names it
   (a name plugins.json saved before stays); a stepped parameter's value
   names are amyx's param_str() texts (up to 6 characters, else cut) unless
   the configuration lists them; the default is amyx's, scaled, unless the
   configuration sets one. The table is built once at startup (static
   initialization, from the amyx descriptor's const tables); amyx's scale
   points have no place in MDT (its continuous parameters are bars).

   Resonator: AMYboard's modal_res (Mutable Instruments' Rings modal /
   string resonator, 6 models, polyphony 1 / 2 / 4, the internal exciter),
   flag PLUGIN_AMYX_RESONATOR. Not called Rings: Mutable Instruments asks
   derivative works not to use the module's name (eurorack's README).

   The mapping (amyx_dsp.h, tulipcc's LV2 adapter as the reference):
   - instance: this adapter's header, then amyx's mem (16-byte aligned:
     mem_req(rate, 128)); amyx's fast_mem is MDT's fast block (API 4);
   - create: init(mem, fast, the host's rate, 128), the fixed settings (the
     internal exciter, the output added to zeroed busses), the MDT defaults,
     then the first model swap prepared and played through (warm-up: blocks
     of silence until the plugin is quiet), so a slot starts as configured;
   - notes: note_on(note, velocity / 127) / note_off; CC 120 / 123:
     all_notes_off; the CC map: a parameter over its range; set_param /
     get_param: MDT's integers scaled to amyx's natural units;
   - render: process() with every input pointing at a zero buffer and the
     outputs zeroed, then int16; begin / part / mix: num_parts /
     process_part / process_mix (done[] all 1). amyx may return k = 0 parts
     with a block still to mix (its FIFO, a fade): begin then returns 1
     part that renders nothing, and mix passes amyx's k;
   - silence (amyx API 7): when is_silent(mem, 128) says so (MDT applies
     events at once, the inputs are zero: bus_in_now() needn't be asked),
     render() / begin() skip the block and the slot transmits nothing;
   - background (amyx API 4): MDT's background() (API 4, from loop());
   - host services (amyx API 10, init_ex): files under the SD card's
     /VINTAGE (file_size, read_file over short device reads, list_dir),
     shared read-only blocks refcounted per key across every instance
     (extmem_malloc: PSRAM on the Teensy, the heap on the ports; an
     instance's remaining references dropped by destroy), status (the
     text copied: the Synth Plugins page and the slot status, MDT API 6;
     non-empty ones logged). Runtime labels (AMYX_DSP_PARAM_RUNTIME_LABELS:
     a program list from data) become MDT's value names at each status():
     the configuration's names where amyx names one, "-" where it names
     none (a tape not found), else amyx's text cut to 6 characters.
     init_ex runs in create() (the UI thread), background() after it in
     the warm-up, then from loop();
   - pitch bend (MDT API 5): pitch_bend(bend / 8192 x the range) in
     semitones, the range an MDT parameter of the adapter's (AX_BEND, not
     amyx's: amyx's hosts own the range) or AMYX_BEND_RANGE; the last bend
     again when the range changes. Channel pressure (MDT API 5): amyx's
     midi() as a channel pressure message (amyx API 9's note_expr is not in
     Synth_AMYX's API 8 header).
   The amyx descriptor is used only through its pointers: no MI header here.
*/
#include "config.h"

#if defined(SYNTH_PLUGINS) && (defined(PLUGIN_AMYX_RESONATOR) || defined(PLUGIN_AMYX_BAZZ) || defined(PLUGIN_AMYX_MD) \
                                || defined(PLUGIN_AMYX_SM) || defined(PLUGIN_AMYX_MT))
#include <new>
#include <atomic>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SD.h>
#include "plugin_api.h"
#include "plugin_dsp.h"
#include <amyx_dsp.h>
#include <amyx_vintage.h>  // amyx-vintage's descriptors (Synth_AMYX_Vintage)

static_assert(AMYX_DSP_API_VERSION >= 10, "Synth_AMYX's amyx_dsp.h: API 10 (host services)");

namespace {

// how an MDT parameter's integer becomes amyx's value (x = MDT value / max)
enum : uint8_t {
  AX_LIN,     // offset + MDT value * scale
  AX_EXP,     // offset * scale^x (a log parameter: MDT's value is the knob's position)
  AX_SQ,      // offset * x^2
  AX_PRESET,  // amyx's preset (load_preset()), MDT value = its index; get: the last one loaded
  AX_BEND,    // the adapter's pitch bend range in semitones (MDT value), not an amyx parameter
};
const uint8_t AMYX_BEND_RANGE = 2;  // semitones, without an AX_BEND parameter

// an MDT parameter: amyx's parameter index, its value from MDT's (kind)
struct AmyxParam {
  const char* name;  // NULL: amyx's short label (API 8), else its label
  int16_t min, max, def;  // MDT's values; def AMYX_DEF: amyx's default, scaled
  const char* unit;
  const char* const* values;  // NULL: amyx's param_str() texts for a stepped parameter
  uint8_t index;
  float offset, scale;
  uint8_t kind;  // AX_*
};
const int16_t AMYX_DEF = INT16_MIN;

// an amyx parameter MDT sets once and doesn't show
struct AmyxFixed {
  uint8_t index;
  float value;
};

struct AmyxCC {
  uint8_t cc;
  uint8_t param;  // MDT's parameter, over its whole range
};

struct AmyxPlugin {
  const amyx_dsp_plugin_t* dsp;
  uint8_t num_params;
  const AmyxParam* params;
  const AmyxFixed* fixed;
  uint8_t num_fixed;
  const AmyxCC* ccs;
  uint8_t num_ccs;
  uint8_t max_parts, part_channels, part_extra_frames;  // amyx's, checked at create()
  bool midi_ccs;  // CCs (but 120, 123) to amyx's midi(): the plugin's own CC map (ccs: none)
};

// MDT's parameter table of a plugin (mdt_param), built at startup
// (amyx_table()): names and value names point into amyx's const tables or
// into text[] (param_str()'s, cut to 6 characters)
struct AmyxTable {
  mdt_param* params;
  const char** values;  // the value names of the stepped parameters, one run each
  char (*text)[7];
  uint16_t num_values;  // values[] and text[]
};

// amyx API 10: a shared read-only block, one per key for every instance
// (AmyxRef: an instance's references to it)
struct AmyxBlock {
  char key[AMYX_DSP_KEY_MAX];
  size_t size;
  void* raw;  // extmem_malloc()'s (PSRAM on the Teensy, else the heap)
  void* mem;  // 16-byte aligned in raw
  uint16_t refs;
  AmyxBlock* next;
};

struct AmyxRef {
  AmyxBlock* block;
  uint16_t n;
};
const uint8_t AMYX_MAX_REFS = 16;  // the blocks one instance may hold at once
const char AMYX_DATA_ROOT[] = "/VINTAGE";  // the host services' data root: the SD card's /VINTAGE

struct Amyx {
  const mdt_host* host;
  const AmyxPlugin* cfg;
  void* mem;  // amyx's state
  amyx_dsp_io_t io;
  uint32_t k;  // amyx's parts this block
  int16_t preset;  // the last preset loaded (AX_PRESET)
  int16_t bend;  // the last pitch bend (MDT API 5), -8192..8191
  uint8_t bend_range;  // semitones (AX_BEND)
  float bpm;  // the tempo amyx got last
  const AmyxTable* table;  // MDT's parameter table (runtime labels)
  amyx_dsp_host_t svc;  // amyx API 10: the host services (ctx: this)
  AmyxRef refs[AMYX_MAX_REFS];  // the shared blocks this instance holds
  char status[2][AMYX_DSP_STATUS_MAX];  // the last status (two: written by background(), read by the UI)
  std::atomic<uint8_t> status_now;  // which of them
  float zero[MDT_PLUGIN_BLOCK];  // every input bus
  float out[AMYX_DSP_NUM_OUT][MDT_PLUGIN_BLOCK];
};

const uint8_t kDone[AMYX_DSP_MAX_PARTS] = { 1, 1, 1, 1, 1, 1, 1, 1 };
const unsigned WARMUP_BLOCKS = 256;  // create(): at most, until the first swap is done and the plugin quiet

PLUGIN_CODE size_t header_size(void)
{
  return (sizeof(Amyx) + 15) & ~(size_t)15;
}

PLUGIN_CODE amyx_dsp_mem_req_t mem_req(const AmyxPlugin* cfg)
{
  return cfg->dsp->mem_req((float)SAMPLE_RATE, MDT_PLUGIN_BLOCK);
}

PLUGIN_CODE size_t amyx_instance_size(const AmyxPlugin* cfg)
{
  return header_size() + mem_req(cfg).mem;
}

PLUGIN_CODE size_t amyx_fast_size(const AmyxPlugin* cfg)
{
  return mem_req(cfg).fast_mem;
}

// the block's io: zero inputs, zeroed outputs (the plugin adds to them)
PLUGIN_CODE void io_begin(Amyx* a, uint16_t frames)
{
  for (unsigned o = 0; o < AMYX_DSP_NUM_OUT; o++)
    memset(a->out[o], 0, frames * sizeof(float));
  a->io.n = frames;
}

PLUGIN_CODE void io_end(Amyx* a)
{
  a->io.frame += a->io.n;
}

// the block may be skipped: amyx says it is quiet (MDT has no pending
// events: they were applied at once; the inputs are zero)
PLUGIN_CODE bool silent(Amyx* a, uint16_t frames)
{
  const amyx_dsp_plugin_t* d = a->cfg->dsp;
  if (d->api_version >= 7 && d->is_silent && d->is_silent(a->mem, frames)) {
    a->io.frame += frames;
    return true;
  }
  return false;
}

PLUGIN_CODE float to_amyx(const AmyxParam& m, int16_t value)
{
  const float x = (float)value / (float)m.max;
  switch (m.kind) {
    case AX_EXP: return m.offset * powf(m.scale, x);
    case AX_SQ: return m.offset * x * x;
    default: return m.offset + value * m.scale;
  }
}

// an amyx value as MDT's (rounded, clamped)
PLUGIN_CODE int16_t to_mdt(const AmyxParam& m, float v)
{
  float f;
  switch (m.kind) {
    case AX_EXP: f = v > m.offset ? m.max * logf(v / m.offset) / logf(m.scale) : 0; break;
    case AX_SQ: f = v > 0 ? m.max * sqrtf(v / m.offset) : 0; break;
    default: f = (v - m.offset) / m.scale; break;
  }
  long i = lroundf(f);
  return (int16_t)(i < m.min ? m.min : (i > m.max ? m.max : i));
}

PLUGIN_CODE void amyx_bend_now(Amyx* a)
{
  const amyx_dsp_plugin_t* d = a->cfg->dsp;
  if (d->pitch_bend)
    d->pitch_bend(a->mem, a->bend * (1.0f / 8192.0f) * a->bend_range);
}

PLUGIN_CODE void set_amyx(Amyx* a, uint8_t param, int16_t value)
{
  const AmyxParam& m = a->cfg->params[param];
  const amyx_dsp_plugin_t* d = a->cfg->dsp;
  if (m.kind == AX_BEND) {
    a->bend_range = (uint8_t)value;
    if (a->bend)
      amyx_bend_now(a);
    return;
  }
  if (m.kind == AX_PRESET) {  // a preset writes the parameters; the same one again changes nothing
    if (value != a->preset && d->load_preset && value >= 0 && (uint32_t)value < d->num_presets) {
      a->preset = value;
      d->load_preset(a->mem, (uint32_t)value);
    }
    return;
  }
  d->set_param(a->mem, m.index, to_amyx(m, value));
}

PLUGIN_CODE int16_t get_amyx(Amyx* a, uint8_t param)
{
  const AmyxParam& m = a->cfg->params[param];
  if (m.kind == AX_PRESET)
    return a->preset;
  if (m.kind == AX_BEND)
    return a->bend_range;
  const float v = a->cfg->dsp->get_param ? a->cfg->dsp->get_param(a->mem, m.index) : 0.0f;
  return to_mdt(m, v);
}

// MDT's parameter table from the configuration and amyx's descriptor
// (static initialization: before anything asks for it)
PLUGIN_CODE void amyx_table(const AmyxPlugin* cfg, const AmyxTable* t, uint16_t max_values)
{
  const amyx_dsp_plugin_t* d = cfg->dsp;
  uint16_t nv = 0;
  for (uint8_t i = 0; i < cfg->num_params; i++) {
    const AmyxParam& m = cfg->params[i];
    mdt_param& p = t->params[i];
    if (m.kind == AX_BEND) {  // the adapter's
      p = { m.name, m.min, m.max, m.def, m.unit, NULL };
      continue;
    }
    if (m.kind == AX_PRESET) {  // named by the configuration, or amyx's preset names (cut to 6)
      p = { m.name, m.min, m.max, m.def == AMYX_DEF ? (int16_t)0 : m.def, NULL, m.values };
      const uint16_t n = (uint16_t)(m.max - m.min + 1);
      if (!p.values && d->preset_name && nv + n <= max_values) {
        for (uint16_t k = 0; k < n; k++) {
          snprintf(t->text[nv + k], sizeof t->text[0], "%s", d->preset_name(m.min + k));
          t->values[nv + k] = t->text[nv + k];
        }
        p.values = &t->values[nv];
        nv += n;
      }
      continue;
    }
    const amyx_dsp_param_t& q = d->params[m.index];
    const amyx_dsp_param_info_t* info = amyx_dsp_param_info(d, m.index);
    p.name = m.name;
    if (!p.name && info)
      p.name = info->short_label ? info->short_label : info->label;
    if (!p.name)
      p.name = q.name;
    p.min = m.min;
    p.max = m.max;
    p.def = m.def == AMYX_DEF ? to_mdt(m, q.def) : m.def;
    p.unit = m.unit;
    p.values = m.values;
    const uint16_t n = (uint16_t)(m.max - m.min + 1);
    const bool runtime = (q.flags & AMYX_DSP_PARAM_RUNTIME_LABELS) != 0;  // names after init: a run of its own
    if ((!p.values || runtime) && (q.flags & AMYX_DSP_PARAM_STEPPED) && d->param_str && nv + n <= max_values) {
      for (uint16_t k = 0; k < n; k++) {
        if (m.values) {  // until an instance names them (amyx_runtime_labels())
          t->values[nv + k] = m.values[k];
          continue;
        }
        char text[AMYX_DSP_LABEL_MAX + 1];
        d->param_str(NULL, m.index, to_amyx(m, (int16_t)(m.min + k)), text, sizeof text);
        snprintf(t->text[nv + k], sizeof t->text[0], "%s", text[0] ? text : "-");  // cut to 6
        t->values[nv + k] = t->text[nv + k];
      }
      p.values = &t->values[nv];
      nv += n;
    }
  }
}

// ---- amyx API 10 host services (init_ex(), background(): the UI thread and loop())

AmyxBlock* amyx_blocks;  // every instance's
std::atomic_flag amyx_blocks_lock = ATOMIC_FLAG_INIT;  // init_ex() (UI thread) against background() (loop())

struct AmyxBlocksHeld {
  AmyxBlocksHeld()
  {
    while (amyx_blocks_lock.test_and_set(std::memory_order_acquire)) {
    }
  }
  ~AmyxBlocksHeld() { amyx_blocks_lock.clear(std::memory_order_release); }
};

// a path relative to the data root as the card's (false: not a relative
// path, or ".." in it)
PLUGIN_CODE bool amyx_path(const char* rel, char* out, size_t size)
{
  if (!rel || rel[0] == '/' || strstr(rel, ".."))
    return false;
  const int n = snprintf(out, size, rel[0] ? "%s/%s" : "%s", AMYX_DATA_ROOT, rel);
  return n > 0 && (size_t)n < size;
}

PLUGIN_CODE int64_t amyx_file_size(void* ctx, const char* rel)
{
  (void)ctx;
  char path[96];
  if (!amyx_path(rel, path, sizeof path))
    return -1;
  File f = SD.open(path, FILE_READ);
  if (!f)
    return -1;
  const int64_t size = f.isDirectory() ? -1 : (int64_t)f.size();
  f.close();
  return size;
}

// n bytes at offset: fewer only at the end of the file (the device's short reads looped over)
PLUGIN_CODE int64_t amyx_read_file(void* ctx, const char* rel, void* dst, uint64_t offset, size_t n)
{
  (void)ctx;
  char path[96];
  if (!amyx_path(rel, path, sizeof path))
    return -1;
  File f = SD.open(path, FILE_READ);
  if (!f)
    return -1;
  if (f.isDirectory()) {
    f.close();
    return -1;
  }
  const uint64_t size = f.size();
  size_t done = 0;
  if (offset < size) {
    if (n > size - offset)
      n = (size_t)(size - offset);
    if (!f.seek(offset)) {
      f.close();
      return -1;
    }
    while (done < n) {
      const size_t want = n - done > 32768 ? 32768 : n - done;
      const int r = (int)f.read((uint8_t*)dst + done, want);
      if (r <= 0)
        break;
      done += (size_t)r;
    }
  }
  f.close();
  return (int64_t)done;
}

PLUGIN_CODE int amyx_list_dir(void* ctx, const char* rel, void (*cb)(void* cb_ctx, const char* name, int64_t size), void* cb_ctx)
{
  (void)ctx;
  char path[96];
  if (!amyx_path(rel ? rel : "", path, sizeof path))
    return -1;
  File dir = SD.open(path, FILE_READ);
  if (!dir)
    return -1;
  if (!dir.isDirectory()) {
    dir.close();
    return -1;
  }
  int count = 0;
  for (;;) {
    File e = dir.openNextFile();
    if (!e)
      break;
    const char* name = e.name();
    if (strcmp(name, ".") != 0 && strcmp(name, "..") != 0) {
      cb(cb_ctx, name, e.isDirectory() ? -1 : (int64_t)e.size());
      count++;
    }
    e.close();
  }
  dir.close();
  return count;
}

// this instance's reference to b, one more (false: it holds too many blocks)
PLUGIN_CODE bool amyx_ref_add(Amyx* a, AmyxBlock* b)
{
  AmyxRef* free_ref = NULL;
  for (uint8_t i = 0; i < AMYX_MAX_REFS; i++) {
    if (a->refs[i].block == b) {
      a->refs[i].n++;
      return true;
    }
    if (!a->refs[i].block && !free_ref)
      free_ref = &a->refs[i];
  }
  if (!free_ref)
    return false;
  free_ref->block = b;
  free_ref->n = 1;
  return true;
}

// n references fewer (the blocks list held); the last frees it
PLUGIN_CODE void amyx_block_drop(AmyxBlock* b, uint16_t n)
{
  b->refs = b->refs > n ? b->refs - n : 0;
  if (b->refs)
    return;
  for (AmyxBlock** p = &amyx_blocks; *p; p = &(*p)->next)
    if (*p == b) {
      *p = b->next;
      break;
    }
  extmem_free(b->raw);
  delete b;
}

PLUGIN_CODE const void* amyx_shared_get(void* ctx, const char* key, size_t size, int (*fill)(void* mem, void* fill_ctx), void* fill_ctx)
{
  Amyx* a = (Amyx*)ctx;
  if (!key || !key[0] || strlen(key) >= AMYX_DSP_KEY_MAX || !size)
    return NULL;
  AmyxBlocksHeld held;  // (a fill holds it too: a second caller waits for the block)
  for (AmyxBlock* b = amyx_blocks; b; b = b->next)
    if (strcmp(b->key, key) == 0) {
      if (b->size != size || !amyx_ref_add(a, b))
        return NULL;
      b->refs++;
      return b->mem;
    }
  AmyxBlock* b = new (std::nothrow) AmyxBlock();
  void* raw = b ? extmem_malloc(size + 15) : NULL;
  if (!raw) {
    delete b;
    return NULL;
  }
  b->raw = raw;
  b->mem = (void*)(((uintptr_t)raw + 15) & ~(uintptr_t)15);
  b->size = size;
  snprintf(b->key, sizeof b->key, "%s", key);
  memset(b->mem, 0, size);
  if ((fill && fill(b->mem, fill_ctx) != 0) || !amyx_ref_add(a, b)) {
    extmem_free(raw);
    delete b;
    return NULL;
  }
  b->refs = 1;
  b->next = amyx_blocks;
  amyx_blocks = b;
  return b->mem;
}

PLUGIN_CODE void amyx_shared_put(void* ctx, const char* key)
{
  Amyx* a = (Amyx*)ctx;
  if (!key)
    return;
  AmyxBlocksHeld held;
  for (uint8_t i = 0; i < AMYX_MAX_REFS; i++) {
    AmyxRef& r = a->refs[i];
    if (r.block && strcmp(r.block->key, key) == 0) {
      AmyxBlock* b = r.block;
      if (--r.n == 0)
        r.block = NULL;
      amyx_block_drop(b, 1);
      return;
    }
  }
}

// destroy(): the references the instance still holds
PLUGIN_CODE void amyx_shared_drop_all(Amyx* a)
{
  AmyxBlocksHeld held;
  for (uint8_t i = 0; i < AMYX_MAX_REFS; i++)
    if (a->refs[i].block) {
      amyx_block_drop(a->refs[i].block, a->refs[i].n);
      a->refs[i].block = NULL;
      a->refs[i].n = 0;
    }
}

// the runtime labels (AMYX_DSP_PARAM_RUNTIME_LABELS) as MDT's value names:
// the configuration's where amyx names one, "-" where it names none, else
// amyx's text cut to 6 characters (the table's run for the parameter)
PLUGIN_CODE void amyx_runtime_labels(Amyx* a)
{
  const AmyxPlugin* cfg = a->cfg;
  const amyx_dsp_plugin_t* d = cfg->dsp;
  const AmyxTable* t = a->table;
  if (!t || !d->param_str)
    return;
  for (uint8_t i = 0; i < cfg->num_params; i++) {
    const AmyxParam& m = cfg->params[i];
    if (m.kind == AX_PRESET || m.kind == AX_BEND || !(d->params[m.index].flags & AMYX_DSP_PARAM_RUNTIME_LABELS))
      continue;
    const mdt_param& p = t->params[i];
    if (!p.values || p.values < t->values || p.values >= t->values + t->num_values)
      continue;  // (no run of its own: the table had no room)
    const uint16_t run = (uint16_t)(p.values - t->values);
    for (int16_t k = 0; k <= p.max - p.min; k++) {
      char text[AMYX_DSP_LABEL_MAX + 1];
      d->param_str(a->mem, m.index, to_amyx(m, (int16_t)(p.min + k)), text, sizeof text);
      if (!text[0])
        t->values[run + k] = "-";
      else if (m.values)
        t->values[run + k] = m.values[k];
      else {
        snprintf(t->text[run + k], sizeof t->text[0], "%s", text);  // cut to 6
        t->values[run + k] = t->text[run + k];
      }
    }
  }
}

PLUGIN_CODE void amyx_status(void* ctx, const char* text)
{
  Amyx* a = (Amyx*)ctx;
  const uint8_t next = a->status_now.load(std::memory_order_relaxed) ^ 1;
  snprintf(a->status[next], sizeof a->status[next], "%s", text ? text : "");
  a->status_now.store(next, std::memory_order_release);
  if (a->status[next][0] && a->host->log) {
    char line[AMYX_DSP_STATUS_MAX + 16];
    snprintf(line, sizeof line, "%s: %s", a->cfg->dsp->name, a->status[next]);
    a->host->log(line);
  }
  amyx_runtime_labels(a);  // (a status() call: the labels may have changed)
}

PLUGIN_CODE const char* amyx_status_text(void* inst)
{
  Amyx* a = (Amyx*)inst;
  return a->status[a->status_now.load(std::memory_order_acquire)];
}

PLUGIN_CODE int amyx_background(void* inst)
{
  Amyx* a = (Amyx*)inst;
  const amyx_dsp_plugin_t* d = a->cfg->dsp;
  return d->api_version >= 4 && d->background ? d->background(a->mem) : 0;
}

PLUGIN_CODE void* amyx_create_fast(const AmyxPlugin* cfg, const AmyxTable* table, const mdt_host* host, void* mem, void* fast)
{
  const amyx_dsp_plugin_t* d = cfg->dsp;
  // the MDT descriptor's literal voice parts must be amyx's
  if (d->api_version < 6 || d->max_parts != cfg->max_parts || d->part_channels != cfg->part_channels
      || d->part_extra_frames > cfg->part_extra_frames || !d->set_param || host->block > MDT_PLUGIN_BLOCK)
    return NULL;
  Amyx* a = new (mem) Amyx();
  a->host = host;
  a->cfg = cfg;
  a->table = table;
  a->mem = (char*)mem + header_size();
  a->svc = { sizeof(amyx_dsp_host_t), a, amyx_file_size, amyx_read_file, amyx_list_dir,
             amyx_shared_get, amyx_shared_put, amyx_status };
  a->bend_range = AMYX_BEND_RANGE;  // (an AX_BEND parameter sets its default below)
  for (unsigned i = 0; i < AMYX_DSP_NUM_IN; i++)
    a->io.in[i] = a->zero;
  for (unsigned o = 0; o < AMYX_DSP_NUM_OUT; o++)
    a->io.out[o] = a->out[o];
  a->io.cv_out[0] = a->io.cv_out[1] = NAN;
  // amyx API 10: init_ex with the host services (a ROM or tape engine's data:
  // loaded by background(), in the warm-up below)
  const bool ok = d->api_version >= 10 && d->init_ex
                    ? d->init_ex(a->mem, fast, host->sample_rate, MDT_PLUGIN_BLOCK, &a->svc) == 0
                    : d->init(a->mem, fast, host->sample_rate, MDT_PLUGIN_BLOCK) == 0;
  if (!ok) {
    amyx_shared_drop_all(a);
    a->~Amyx();
    return NULL;
  }
  for (uint8_t i = 0; i < cfg->num_fixed; i++)
    d->set_param(a->mem, cfg->fixed[i].index, cfg->fixed[i].value);
  for (uint8_t i = 0; i < cfg->num_params; i++)
    set_amyx(a, i, table->params[i].def);
  // warm-up: the defaults' swap (a model / polyphony other than amyx's
  // default) prepared and played through, then silence until it is quiet
  for (unsigned b = 0; b < WARMUP_BLOCKS; b++) {
    while (amyx_background(a)) {
    }
    if (silent(a, host->block))
      break;
    io_begin(a, host->block);
    d->process(a->mem, &a->io);
    io_end(a);
  }
  return a;
}

PLUGIN_CODE void amyx_destroy(void* inst)
{
  Amyx* a = (Amyx*)inst;
  amyx_shared_drop_all(a);  // amyx has no deinit: the host drops what the instance still holds
  a->~Amyx();
}

// the sequencer's tempo to amyx (tempo-synced modulation), when it changed:
// with a note (a control call, never during process())
PLUGIN_CODE void amyx_tempo(Amyx* a)
{
  const amyx_dsp_plugin_t* d = a->cfg->dsp;
  if (!d->tempo || !a->host->tempo)
    return;
  const float bpm = a->host->tempo();
  if (bpm > 0 && bpm != a->bpm) {
    a->bpm = bpm;
    d->tempo(a->mem, bpm);
  }
}

PLUGIN_CODE void amyx_note_on(void* inst, uint8_t note, uint8_t velocity)
{
  Amyx* a = (Amyx*)inst;
  amyx_tempo(a);
  if (a->cfg->dsp->note_on)
    a->cfg->dsp->note_on(a->mem, note, velocity * (1.0f / 127.0f));
}

PLUGIN_CODE void amyx_note_off(void* inst, uint8_t note)
{
  Amyx* a = (Amyx*)inst;
  if (a->cfg->dsp->note_off)
    a->cfg->dsp->note_off(a->mem, note);
}

PLUGIN_CODE void amyx_control(void* inst, uint8_t cc, uint8_t value)
{
  Amyx* a = (Amyx*)inst;
  const AmyxPlugin* cfg = a->cfg;
  if (cc == 120 || cc == 123) {
    if (cfg->dsp->all_notes_off)
      cfg->dsp->all_notes_off(a->mem);
    return;
  }
  if (cfg->midi_ccs && cfg->dsp->midi) {  // the plugin's own CC map (set_param: get_param follows)
    const uint8_t msg[3] = { 0xB0, cc, value };
    cfg->dsp->midi(a->mem, msg, 3);
    return;
  }
  for (uint8_t i = 0; i < cfg->num_ccs; i++)
    if (cfg->ccs[i].cc == cc) {
      const AmyxParam& p = cfg->params[cfg->ccs[i].param];
      set_amyx(a, cfg->ccs[i].param, (int16_t)(p.min + (value * (p.max - p.min) + 63) / 127));
    }
}

PLUGIN_CODE void amyx_pitch_bend(void* inst, int16_t bend)
{
  Amyx* a = (Amyx*)inst;
  a->bend = bend;
  amyx_bend_now(a);
}

PLUGIN_CODE void amyx_pressure(void* inst, uint8_t value)
{
  Amyx* a = (Amyx*)inst;
  if (a->cfg->dsp->midi) {
    const uint8_t msg[2] = { 0xD0, value };
    a->cfg->dsp->midi(a->mem, msg, 2);
  }
}

PLUGIN_CODE bool amyx_render(void* inst, int16_t* left, int16_t* right, uint16_t frames)
{
  Amyx* a = (Amyx*)inst;
  if (silent(a, frames))
    return false;
  io_begin(a, frames);
  a->cfg->dsp->process(a->mem, &a->io);
  io_end(a);
  a->host->dsp->to_int16(a->out[AMYX_DSP_OUT_DAC_L], a->out[AMYX_DSP_OUT_DAC_R], left, right, frames);
  return true;
}

PLUGIN_CODE uint8_t amyx_begin(void* inst, uint16_t frames)
{
  Amyx* a = (Amyx*)inst;
  if (silent(a, frames))
    return 0;
  io_begin(a, frames);
  a->k = a->cfg->dsp->num_parts(a->mem, &a->io);
  return a->k > 0 ? (uint8_t)a->k : 1;  // k = 0: still a block to mix
}

PLUGIN_CODE void amyx_part(void* inst, uint8_t p, float* const* scratch, uint16_t frames)
{
  Amyx* a = (Amyx*)inst;
  if (p < a->k)
    a->cfg->dsp->process_part(a->mem, &a->io, p, scratch);
}

PLUGIN_CODE bool amyx_mix(void* inst, float* const* const* scratch, uint8_t k, int16_t* left, int16_t* right, uint16_t frames)
{
  Amyx* a = (Amyx*)inst;
  a->cfg->dsp->process_mix(a->mem, &a->io, scratch, kDone, a->k);
  io_end(a);
  a->host->dsp->to_int16(a->out[AMYX_DSP_OUT_DAC_L], a->out[AMYX_DSP_OUT_DAC_R], left, right, frames);
  return true;
}

PLUGIN_CODE void amyx_set_param(void* inst, uint8_t index, int16_t value)
{
  Amyx* a = (Amyx*)inst;
  if (index < a->cfg->num_params)
    set_amyx(a, index, value);
}

PLUGIN_CODE int16_t amyx_get_param(void* inst, uint8_t index)
{
  Amyx* a = (Amyx*)inst;
  return index < a->cfg->num_params ? get_amyx(a, index) : 0;
}

}  // namespace

// one MDT descriptor per amyx plugin: its configuration CFG (an AmyxPlugin),
// MDT's name, the literal voice parts (checked against amyx's at create()),
// VALUES: room for the value names taken from amyx (amyx_table())
#define AMYX_PLUGIN(VAR, CFG, NAME, PARTS, CHANNELS, EXTRA, VALUES) \
  namespace { \
  const char VAR##_name[] PLUGIN_TABLE = NAME; \
  const uint8_t VAR##_num_params = sizeof(CFG##_params) / sizeof(CFG##_params[0]); \
  mdt_param VAR##_params[VAR##_num_params]; \
  const char* VAR##_values[VALUES]; \
  char VAR##_text[VALUES][7]; \
  const AmyxTable VAR##_table = { VAR##_params, VAR##_values, VAR##_text, VALUES }; \
  struct VAR##_init_t { \
    VAR##_init_t() { amyx_table(&CFG, &VAR##_table, VALUES); } \
  } VAR##_init; \
  PLUGIN_CODE size_t VAR##_size(void) { return amyx_instance_size(&CFG); } \
  PLUGIN_CODE size_t VAR##_fast_size(void) { return amyx_fast_size(&CFG); } \
  PLUGIN_CODE void* VAR##_create(const mdt_host* host, void* mem) { return amyx_create_fast(&CFG, &VAR##_table, host, mem, NULL); } \
  PLUGIN_CODE void* VAR##_create_fast(const mdt_host* host, void* mem, void* fast) { return amyx_create_fast(&CFG, &VAR##_table, host, mem, fast); } \
  PLUGIN_CODE const mdt_param* VAR##_param(uint8_t index) { return index < VAR##_num_params ? &VAR##_params[index] : NULL; } \
  } \
  extern const mdt_plugin_desc VAR; \
  const mdt_plugin_desc VAR PLUGIN_TABLE = { \
    MDT_PLUGIN_API, VAR##_name, VAR##_num_params, \
    VAR##_size, VAR##_create, amyx_destroy, amyx_note_on, amyx_note_off, amyx_control, amyx_render, \
    VAR##_param, amyx_set_param, amyx_get_param, \
    PARTS, CHANNELS, amyx_begin, amyx_part, amyx_mix, \
    EXTRA, amyx_background, VAR##_fast_size, VAR##_create_fast, \
    amyx_pitch_bend, amyx_pressure, \
    amyx_status_text \
  }

#ifdef PLUGIN_AMYX_RESONATOR
// Resonator: modal_res (amyx parameter indices: modal_res.cc's enum, stable)
extern "C" const amyx_dsp_plugin_t amyx_dsp_plugin_modal_res;

namespace {
enum { R_STRUCTURE, R_BRIGHTNESS, R_DAMPING, R_POSITION, R_MODEL, R_POLY, R_CHORD, R_COARSE, R_EXCITER, R_STRUM,
       R_IN_GAIN, R_LEVEL, R_ROUTE, R_STEREO, R_MODEL_ACTIVE, R_NOTE_MODE };

// MDT's value names where amyx's are longer than 6 characters (the others:
// amyx's: Poly 1 / 2 / 4, the chords of polyphony 1 and 2, Notes Mono /
// Poly; with 4 voices modal_res plays two-note intervals instead: -Oct, M2,
// m3, M3, 4th, 5th, M6, m7, M7, Oct, +-Oct)
const char* const kRingsModels[] = { "Modal", "Sympat", "String", "FM", "SympQ", "StrVrb" };
const char* const kRingsStereo[] = { "OddEvn", "Mono", "Auto" };

// the names: amyx's labels, but Poly and Notes (plugins.json has them)
const AmyxParam rings_cfg_params[] = {
  { NULL, 0, 100, AMYX_DEF, "", NULL, R_STRUCTURE, 0, 0.01f },
  { NULL, 0, 100, AMYX_DEF, "", NULL, R_BRIGHTNESS, 0, 0.01f },
  { NULL, 0, 100, AMYX_DEF, "", NULL, R_DAMPING, 0, 0.01f },
  { NULL, 0, 100, AMYX_DEF, "", NULL, R_POSITION, 0, 0.01f },
  { NULL, 0, 5, AMYX_DEF, NULL, kRingsModels, R_MODEL, 0, 1 },
  { "Poly", 0, 2, 2, NULL, NULL, R_POLY, 0, 1 },          // 4 voices: chords play polyphonically
  { NULL, 0, 10, AMYX_DEF, NULL, NULL, R_CHORD, 0, 1 },
  { NULL, -48, 48, AMYX_DEF, "st", NULL, R_COARSE, 0, 1 },
  { NULL, 0, 100, AMYX_DEF, "", NULL, R_LEVEL, 0, 0.01f },
  { NULL, 0, 2, 1, NULL, kRingsStereo, R_STEREO, 0, 1 },  // Mono: the odd / even outputs summed (until a slot feeds two mono strips)
  { "Notes", 0, 1, 1, NULL, NULL, R_NOTE_MODE, 0, 1 },    // Poly: each note-on strums a voice of its own, with velocity
};
// a synth slot: the internal exciter, strummed by notes, added to the (zeroed) DAC busses
const AmyxFixed rings_cfg_fixed[] = { { R_EXCITER, 2 }, { R_STRUM, 0 }, { R_ROUTE, 0 } };
const AmyxCC rings_cfg_ccs[] = { { 1, 1 }, { 7, 8 }, { 71, 2 }, { 74, 1 }, { 75, 0 }, { 76, 3 } };

const AmyxPlugin rings_cfg = {
  &amyx_dsp_plugin_modal_res,
  sizeof(rings_cfg_params) / sizeof(rings_cfg_params[0]), rings_cfg_params,
  rings_cfg_fixed, sizeof(rings_cfg_fixed) / sizeof(rings_cfg_fixed[0]),
  rings_cfg_ccs, sizeof(rings_cfg_ccs) / sizeof(rings_cfg_ccs[0]),
  4, 2, 15
};
}

AMYX_PLUGIN(plugin_amyx_resonator, rings_cfg, "Resonator", 4, 2, 15, 16);
#endif

#ifdef PLUGIN_AMYX_BAZZ
// Bazz: amyx-bazzline's bazz_voice, one bass voice of LXRXXL BAZZLINE (DB-01
// style). PRIVATE BUILDS ONLY: its voice is LXR02 Open-Source code
// (non-commercial), which GPL-3 MDT binaries can't carry when distributed;
// nothing of it is in this repository: the host build compiles it from an
// amyx-bazzline checkout (CMake -DMDT_BAZZ_DIR=..., port/PLUGIN_PLAN_BAZZ.md).
// One voice (legato: a note over a held key slides), no parts; its own CC
// map through midi() (bazz_voice.c); the presets: init and BAZZLINE's eight
// factory sounds; silent (is_silent) once the voice sleeps; tempo at
// note-on. Log parameters as BAZZLINE's knobs (0..100: value = a * b^x, its
// curves), Pitch Env on its squared knob, Level in dB. (amyx parameter
// indices: bazz_map.h's enum, stable: append only)
extern "C" const amyx_dsp_plugin_t amyx_dsp_plugin_bazz_voice;

namespace {
enum { B_OSC_MODE, B_WAVE, B_WAVE_POS, B_FM_RATIO, B_FM_LVL, B_SUB_LVL, B_NOISE_LVL, B_SW_MODE, B_DETUNE, B_SW_RATE,
       B_SW_MIX, B_FMODEL, B_FMODE, B_CUTOFF, B_RESO, B_VCF_ENV, B_VCF_ATK, B_VCF_DEC, B_KEYTRACK, B_DRIVE,
       B_DRIVE_POS, B_CURVE, B_TONE, B_VCA_ATK, B_VCA_ENV, B_LEVEL, B_PAN, B_ACC_AMT, B_ACC_SWEEP, B_SLIDE,
       B_ENV_CV, B_PITCH_DEC, B_MOD_WAVE, B_MOD_DEST, B_LFO_LVL, B_MOD_SYNC, B_LFO_RATE, B_LFO_DIV, B_ROUTE };

// MDT's value names where amyx's are longer than 6 characters
const char* const kBazzPresets[] = { "init", "acid", "db01", "reese", "sub", "fmgrwl", "808", "pluck", "wave" };
const char* const kBazzWave[] = { "Square", "Saw", "Tri" };
const char* const kBazzFModel[] = { "Polivk", "Diode" };
const char* const kBazzModWave[] = { "Tri", "Saw", "Square", "S&H", "Noise" };
const char* const kBazzModDest[] = { "Pitch", "Cutoff", "Drive", "WavFM" };

#define BZ_PCT(I) { NULL, 0, 100, AMYX_DEF, "%", NULL, I, 0, 1, AX_LIN }
#define BZ_KNOB(I, A, B) { NULL, 0, 100, AMYX_DEF, "", NULL, I, A, B, AX_EXP }
#define BZ_STEP(I, MAX, VALUES) { NULL, 0, MAX, AMYX_DEF, NULL, VALUES, I, 0, 1, AX_LIN }
// the names: amyx's short labels (param_info); the knobs' curves: BAZZLINE's (bazz_map.h)
const AmyxParam bazz_cfg_params[] = {
  { "Preset", 0, 8, 0, NULL, kBazzPresets, 0, 0, 1, AX_PRESET },  // first: plugins.json's values follow it
  BZ_STEP(B_OSC_MODE, 2, NULL),
  BZ_STEP(B_WAVE, 2, kBazzWave),
  BZ_PCT(B_WAVE_POS),
  BZ_STEP(B_FM_RATIO, 13, NULL),
  BZ_PCT(B_FM_LVL),
  BZ_PCT(B_SUB_LVL),
  BZ_PCT(B_NOISE_LVL),
  BZ_STEP(B_SW_MODE, 1, NULL),
  BZ_PCT(B_DETUNE),
  BZ_KNOB(B_SW_RATE, 0.05f, 120.f),
  BZ_PCT(B_SW_MIX),
  BZ_STEP(B_FMODEL, 1, kBazzFModel),
  BZ_STEP(B_FMODE, 1, NULL),
  BZ_KNOB(B_CUTOFF, 30.f, 588.133557f),
  BZ_PCT(B_RESO),
  { NULL, 0, 100, AMYX_DEF, "", NULL, B_VCF_ENV, 0, 0.06f, AX_LIN },  // 0..6 octaves
  BZ_KNOB(B_VCF_ATK, 0.0005f, 2000.f),
  BZ_KNOB(B_VCF_DEC, 0.01f, 300.f),
  BZ_PCT(B_KEYTRACK),
  BZ_PCT(B_DRIVE),
  BZ_STEP(B_DRIVE_POS, 1, NULL),
  BZ_STEP(B_CURVE, 2, NULL),
  BZ_KNOB(B_TONE, 500.f, 40.f),
  BZ_KNOB(B_VCA_ATK, 0.0005f, 2000.f),
  BZ_KNOB(B_VCA_ENV, 0.015f, 330.f),  // 0..2: Gate (the VCA follows the key)
  { NULL, -60, 2, AMYX_DEF, "dB", NULL, B_LEVEL, 0, 1, AX_LIN },  // -60: off
  { NULL, -100, 100, AMYX_DEF, "", NULL, B_PAN, 0, 1, AX_LIN },
  BZ_PCT(B_ACC_AMT),
  BZ_PCT(B_ACC_SWEEP),
  BZ_KNOB(B_SLIDE, 0.005f, 120.f),
  { NULL, 0, 100, AMYX_DEF, "", NULL, B_ENV_CV, 48.f, 0, AX_SQ },  // 48 x^2 semitones
  BZ_KNOB(B_PITCH_DEC, 0.005f, 200.f),
  BZ_STEP(B_MOD_WAVE, 4, kBazzModWave),
  BZ_STEP(B_MOD_DEST, 3, kBazzModDest),
  BZ_PCT(B_LFO_LVL),
  BZ_STEP(B_MOD_SYNC, 1, NULL),
  BZ_KNOB(B_LFO_RATE, 0.05f, 776.046882f),  // Sync Free
  BZ_STEP(B_LFO_DIV, 9, NULL),               // Sync Tempo
};
#undef BZ_PCT
#undef BZ_KNOB
#undef BZ_STEP
// the output: added to the (zeroed) DAC busses
const AmyxFixed bazz_cfg_fixed[] = { { B_ROUTE, 0 } };

const AmyxPlugin bazz_cfg = {
  &amyx_dsp_plugin_bazz_voice,
  sizeof(bazz_cfg_params) / sizeof(bazz_cfg_params[0]), bazz_cfg_params,
  bazz_cfg_fixed, sizeof(bazz_cfg_fixed) / sizeof(bazz_cfg_fixed[0]),
  NULL, 0,
  0, 0, 0,
  true
};
}

AMYX_PLUGIN(plugin_amyx_bazz, bazz_cfg, "Bazz", 0, 0, 0, 40);
#endif

#ifdef PLUGIN_AMYX_MD
// MD: amyx-vintage's md, Michi71's PicoFaceMD (PicoVintageSynthCollection),
// a monophonic three-oscillator ladder synth modelled on a 1970s classic,
// GPL-3 (third-party/Synth_AMYX_Vintage). One voice, no parts; its own CC
// map through midi() (the engine's table: CC 1 mod wheel, 7 volume, 71
// emphasis, 74 cutoff, ...) and program change; silent (is_silent) once the
// voice has ended and its tail decayed. The parameters: amyx's 62 in the
// panel's order and units (knobs 0..10 as 0..100, Tune / Cutoff / Frequency
// in hundredths: the programs' detunes), the names amyx's short labels, the value names its
// param_str(); first the Program (amyx's presets) and the Bend range (the
// adapter's: amyx bends in semitones). Dly+Rev: the engine's own delay and
// reverb slots, off by default (MDT has both per slot); the chorus stays.
// (amyx parameter indices: md.c's table, stable: append only)
namespace {
// the 25 programs, six characters each (Taurus Bass: amyx-vintage's Pedal Bass)
const char* const kMdPrograms[] = { "FatBas", "Lead", "Pedal", "Brass", "Funk", "Flute", "Whistl", "String", "HardLd",
                                    "Wobble", "Vibrat", "Perc", "Snare", "Wind", "Organ", "Clav", "SubBas", "Growl",
                                    "Reso", "Bell", "Space", "Trumpt", "Detune", "Sixth", "Shine" };

#define MD_KNOB(I) { NULL, 0, 100, AMYX_DEF, "", NULL, I, 0, 0.1f, AX_LIN }   // 0..10
#define MD_BIP(I, S) { NULL, -(S) * 100, (S) * 100, AMYX_DEF, "", NULL, I, 0, 0.01f, AX_LIN }   // -S..S in hundredths (detunes)
#define MD_STEP(I, MAX) { NULL, 0, MAX, AMYX_DEF, NULL, NULL, I, 0, 1, AX_LIN }
const AmyxParam md_cfg_params[] = {
  { "Program", 0, 24, 0, NULL, kMdPrograms, 0, 0, 1, AX_PRESET },  // first: plugins.json's values follow it
  { "Bend", 0, 12, 2, "st", NULL, 0, 0, 1, AX_BEND },              // the engine's most: 12
  MD_BIP(0, 5), MD_KNOB(1), MD_STEP(2, 1), MD_KNOB(3),             // Control
  MD_KNOB(4), MD_STEP(5, 1), MD_STEP(6, 1),                        // Modulation
  MD_STEP(7, 5), MD_STEP(8, 5),                                    // Osc 1
  MD_STEP(9, 5), MD_BIP(10, 7), MD_STEP(11, 5),                    // Osc 2
  MD_STEP(12, 5), MD_BIP(13, 7), MD_STEP(14, 5),                   // Osc 3
  MD_KNOB(15), MD_STEP(16, 1), MD_KNOB(17), MD_STEP(18, 1),        // Mixer
  MD_KNOB(19), MD_STEP(20, 1), MD_KNOB(21), MD_STEP(22, 1),
  MD_STEP(23, 1), MD_KNOB(24), MD_STEP(25, 1),
  MD_BIP(26, 4), MD_KNOB(27), MD_KNOB(28), MD_STEP(29, 1),         // Filter
  MD_STEP(30, 1), MD_STEP(31, 1),                                  // keyboard control
  MD_KNOB(32), MD_KNOB(33), MD_KNOB(34),                           // filter contour
  MD_KNOB(35), MD_KNOB(36), MD_KNOB(37), MD_STEP(38, 1),           // loudness contour
  MD_KNOB(39), MD_STEP(40, 1),                                     // Output
  MD_KNOB(41), MD_KNOB(42), MD_KNOB(43),                           // Voicing
  MD_STEP(44, 2), MD_STEP(45, 1), MD_STEP(46, 4),                  // Keyboard
  MD_STEP(47, 3), MD_STEP(48, 3), MD_STEP(49, 1),                  // FX: slots A, B, Dly+Rev
  MD_KNOB(50), MD_KNOB(51), MD_KNOB(52), MD_KNOB(53),              // Chorus
  MD_KNOB(54), MD_KNOB(55), MD_KNOB(56), MD_KNOB(57),              // Delay
  MD_KNOB(58), MD_KNOB(59), MD_KNOB(60), MD_KNOB(61),              // Reverb
};
#undef MD_KNOB
#undef MD_BIP
#undef MD_STEP

const AmyxPlugin md_cfg = {
  &amyx_dsp_plugin_md,
  sizeof(md_cfg_params) / sizeof(md_cfg_params[0]), md_cfg_params,
  NULL, 0,
  NULL, 0,
  0, 0, 0,
  true
};
}

AMYX_PLUGIN(plugin_amyx_md, md_cfg, "MD", 0, 0, 0, 90);
#endif

#ifdef PLUGIN_AMYX_SM
// SM: amyx-vintage's sm, Michi71's PicoFaceSM (PicoVintageSynthCollection),
// a divide-down string ensemble rebuilt from a 1970s string machine's
// schematics: one master oscillator divided down to all 49 keys (no voices,
// no parts), string and brass registers, a monophonic bass section, the
// three-line ensemble, a phaser; GPL-3 (third-party/Synth_AMYX_Vintage).
// Its own CC map through midi() (the instrument's: 7 volume, 72 / 73
// sustain / crescendo, 74 tone, 80..85 the registers, 93 ensemble, 95
// phaser, ...), notes folded into C2..C6, no velocity; silent (is_silent)
// once no key sounds and the tail decayed. The parameters: amyx's 27 by the
// panel's sections, names its short labels; levels and depths in %, the
// times and rates as knobs 0..100 on amyx's curves (log: AX_EXP), Tune in
// cents, the voicing in tenths of a semitone (the programs' values exact),
// Keys 1..49; first the Program (amyx's presets) and the Bend range (the
// adapter's). (amyx parameter indices: sm.c's table, stable: append only)
namespace {
// the 8 programs, six characters each
const char* const kSmPrograms[] = { "Violin", "VlaVln", "Full", "CelVla", "Brass", "StrBrs", "CBass", "Swell" };

#define SM_PCT(I) { NULL, 0, 100, AMYX_DEF, "%", NULL, I, 0, 1, AX_LIN }
#define SM_SW(I) { NULL, 0, 1, AMYX_DEF, NULL, NULL, I, 0, 1, AX_LIN }
#define SM_KNOB(I, A, B) { NULL, 0, 100, AMYX_DEF, "", NULL, I, A, B, AX_LIN }   // 0..100: A + x B
#define SM_LOG(I, A, B) { NULL, 0, 100, AMYX_DEF, "", NULL, I, A, B, AX_EXP }    // 0..100: A B^(x/100)
#define SM_TENTH(I) { NULL, -200, 600, AMYX_DEF, "", NULL, I, 0, 0.1f, AX_LIN }  // -20..+60 semitones in tenths
const AmyxParam sm_cfg_params[] = {
  { "Program", 0, 7, 0, NULL, kSmPrograms, 0, 0, 1, AX_PRESET },  // first: plugins.json's values follow it
  { "Bend", 0, 12, 2, "st", NULL, 0, 0, 1, AX_BEND },             // the engine's most: 12
  SM_SW(0), SM_SW(1), SM_PCT(2),                                   // Bass: contrabass, cello, volume
  SM_SW(3), SM_SW(4), SM_SW(5), SM_SW(6),                          // Registers: viola, violin, trumpet, horn
  SM_LOG(7, 0.005f, 300.f), SM_LOG(8, 0.02f, 200.f), SM_PCT(9),    // Output: crescendo, sustain (s), volume,
  { NULL, -100, 100, AMYX_DEF, "ct", NULL, 10, 0, 0.01f, AX_LIN }, //   tune
  SM_SW(11), SM_LOG(12, 2941.5f, 4.f), SM_PCT(13),                 // Ensemble: on, tone (Hz), width
  SM_KNOB(14, 3.f, 0.06f), SM_PCT(15), SM_KNOB(16, 0.3f, 0.006f), SM_PCT(17),   // tremolo, chorus (Hz, depth)
  SM_SW(18), SM_LOG(19, 0.05f, 160.f), SM_PCT(20),                 // Phaser: on, rate (Hz), colour
  SM_TENTH(21), SM_TENTH(22), SM_TENTH(23), SM_TENTH(24),          // Voicing: tone LP / HP / shelf, formant
  SM_PCT(25), { NULL, 1, 49, AMYX_DEF, NULL, NULL, 26, 0, 1, AX_LIN },   // shaper, keys
};
#undef SM_PCT
#undef SM_SW
#undef SM_KNOB
#undef SM_LOG
#undef SM_TENTH

const AmyxPlugin sm_cfg = {
  &amyx_dsp_plugin_sm,
  sizeof(sm_cfg_params) / sizeof(sm_cfg_params[0]), sm_cfg_params,
  NULL, 0,
  NULL, 0,
  0, 0, 0,
  true
};
}

AMYX_PLUGIN(plugin_amyx_sm, sm_cfg, "SM", 0, 0, 0, 70);
#endif

#ifdef PLUGIN_AMYX_MT
// MT: amyx-vintage's mt, Michi71's PicoFaceMT (PicoVintageSynthCollection),
// a tape replay keyboard: every key a tape, three tracks and a selector
// between them, one capstan (wow, flutter), the key click; 16 voices, mono;
// GPL-3 (third-party/Synth_AMYX_Vintage). Its ten tapes are Taijiguy's
// recordings of a 1973 tape replay keyboard, CC BY 4.0 (the credit:
// third-party/Synth_AMYX_Vintage/NOTICE, port/README.md), files on the SD
// card: /VINTAGE/MELLOTRON/<TAPE>.RAW (amyx-vintage's tools/mt_tapes.py
// writes them), loaded through amyx's host services (above) when a track
// needs one, shared by every instance; without its file a track is silent
// and the status says MISSING. The tapes' names: the runtime labels of
// Tape A / B / C ("-": not on the card). Its own CC map through midi() (3
// track, 7 volume, 12 / 13 wow / flutter, 64 sustain, 71 drive, 72 / 73
// release / attack, 74 tone); velocity; silent (is_silent) once no voice
// sounds. The parameters: amyx's 18, names its short labels; Track 0..100
// (A, 50 B, 100 C), levels in %, Pitch in cents, Attack and Release as
// knobs on amyx's curves, Rewind 0..100 (0..2 s), Voices 1..16; the Bend
// range the adapter's. (amyx parameter indices: mt.c's table, stable:
// append only)
namespace {
// the ten tapes, six characters each (amyx's bank order)
const char* const kMtTapes[] = { "GC3Brs", "300AVn", "300BVn", "Cello", "Choir", "String", "Woodwd", "3Vlns", "Brass", "Flute" };

#define MT_PCT(I) { NULL, 0, 100, AMYX_DEF, "%", NULL, I, 0, 1, AX_LIN }
#define MT_TAPE(I) { NULL, 0, 9, AMYX_DEF, NULL, kMtTapes, I, 0, 1, AX_LIN }
const AmyxParam mt_cfg_params[] = {
  MT_TAPE(0),                                                      // first: Tape A (MIDI program change's)
  { "Bend", 0, 12, 2, "st", NULL, 0, 0, 1, AX_BEND },              // the engine's most: 12
  MT_TAPE(1), MT_TAPE(2),
  { NULL, 0, 100, AMYX_DEF, "", NULL, 3, 0, 0.02f, AX_LIN },       // track: 0 A .. 50 B .. 100 C
  MT_PCT(4), MT_PCT(5), MT_PCT(6),                                 // volume, tone, drive
  { NULL, -200, 200, AMYX_DEF, "ct", NULL, 7, 0, 1, AX_LIN },      // pitch
  MT_PCT(8), MT_PCT(9), MT_PCT(10),                                // wow, flutter, drag
  { NULL, 0, 100, AMYX_DEF, "", NULL, 11, 1.f, 500.f, AX_EXP },    // attack (1 ms x 500^x)
  { NULL, 0, 100, AMYX_DEF, "", NULL, 12, 0.005f, 600.f, AX_EXP }, // release (5 ms x 600^x)
  MT_PCT(13), MT_PCT(14),                                          // velocity, click
  { NULL, 0, 1, AMYX_DEF, NULL, NULL, 15, 0, 1, AX_LIN },          // tape limit (8 s)
  { NULL, 0, 100, AMYX_DEF, "", NULL, 16, 0, 0.02f, AX_LIN },      // rewind (0..2 s)
  { NULL, 1, 16, AMYX_DEF, NULL, NULL, 17, 0, 1, AX_LIN },         // voices
};
#undef MT_PCT
#undef MT_TAPE

const AmyxPlugin mt_cfg = {
  &amyx_dsp_plugin_mt,
  sizeof(mt_cfg_params) / sizeof(mt_cfg_params[0]), mt_cfg_params,
  NULL, 0,
  NULL, 0,
  0, 0, 0,
  true
};
}

AMYX_PLUGIN(plugin_amyx_mt, mt_cfg, "MT", 0, 0, 0, 50);
#endif
#endif
