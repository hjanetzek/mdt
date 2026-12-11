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
   - background (amyx API 4): MDT's background() (API 4, from loop()).
   The amyx descriptor is used only through its pointers: no MI header here.
*/
#include "config.h"

#if defined(SYNTH_PLUGINS) && defined(PLUGIN_AMYX_RESONATOR)
#include <new>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "plugin_api.h"
#include "plugin_dsp.h"
#include <amyx_dsp.h>

namespace {

// an MDT parameter: amyx's parameter index, amyx value = offset + MDT value * scale
struct AmyxParam {
  const char* name;  // NULL: amyx's short label (API 8), else its label
  int16_t min, max, def;  // MDT's values; def AMYX_DEF: amyx's default, scaled
  const char* unit;
  const char* const* values;  // NULL: amyx's param_str() texts for a stepped parameter
  uint8_t index;
  float offset, scale;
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

struct Amyx {
  const mdt_host* host;
  const AmyxPlugin* cfg;
  void* mem;  // amyx's state
  amyx_dsp_io_t io;
  uint32_t k;  // amyx's parts this block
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

PLUGIN_CODE void set_amyx(Amyx* a, uint8_t param, int16_t value)
{
  const AmyxParam& m = a->cfg->params[param];
  a->cfg->dsp->set_param(a->mem, m.index, m.offset + value * m.scale);
}

// an amyx value as MDT's (rounded, clamped)
PLUGIN_CODE int16_t to_mdt(const AmyxParam& m, float v)
{
  long i = lroundf((v - m.offset) / m.scale);
  return (int16_t)(i < m.min ? m.min : (i > m.max ? m.max : i));
}

PLUGIN_CODE int16_t get_amyx(Amyx* a, uint8_t param)
{
  const AmyxParam& m = a->cfg->params[param];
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
    const amyx_dsp_param_t& q = d->params[m.index];
    const amyx_dsp_param_info_t* info = amyx_dsp_param_info(d, m.index);
    mdt_param& p = t->params[i];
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
    if (!p.values && (q.flags & AMYX_DSP_PARAM_STEPPED) && d->param_str && nv + n <= max_values) {
      for (uint16_t k = 0; k < n; k++) {
        char text[AMYX_DSP_LABEL_MAX + 1];
        d->param_str(NULL, m.index, m.offset + (m.min + k) * m.scale, text, sizeof text);
        snprintf(t->text[nv + k], sizeof t->text[0], "%s", text);  // cut to 6
        t->values[nv + k] = t->text[nv + k];
      }
      p.values = &t->values[nv];
      nv += n;
    }
  }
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
  a->mem = (char*)mem + header_size();
  for (unsigned i = 0; i < AMYX_DSP_NUM_IN; i++)
    a->io.in[i] = a->zero;
  for (unsigned o = 0; o < AMYX_DSP_NUM_OUT; o++)
    a->io.out[o] = a->out[o];
  a->io.cv_out[0] = a->io.cv_out[1] = NAN;
  if (d->init(a->mem, fast, host->sample_rate, MDT_PLUGIN_BLOCK) != 0)
    return NULL;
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
  ((Amyx*)inst)->~Amyx();
}

PLUGIN_CODE void amyx_note_on(void* inst, uint8_t note, uint8_t velocity)
{
  Amyx* a = (Amyx*)inst;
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
  for (uint8_t i = 0; i < cfg->num_ccs; i++)
    if (cfg->ccs[i].cc == cc) {
      const AmyxParam& p = cfg->params[cfg->ccs[i].param];
      set_amyx(a, cfg->ccs[i].param, (int16_t)(p.min + (value * (p.max - p.min) + 63) / 127));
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
    EXTRA, amyx_background, VAR##_fast_size, VAR##_create_fast \
  }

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
