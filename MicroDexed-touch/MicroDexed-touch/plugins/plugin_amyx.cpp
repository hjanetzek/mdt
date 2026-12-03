/*
   MicroDexed-touch synth plugins from AMYboard's amyx_dsp plugins
   (third-party/Synth_AMYX, MIT; port/PLUGIN_PLAN_RINGS.md): one generic
   adapter turns an amyx_dsp_plugin_t (amyx API 6 / 7) into an
   mdt_plugin_desc, with a small MDT-side configuration per plugin (name,
   parameters with their scaling and labels, fixed settings, a CC map).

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
     events at once, the inputs are zero), render() / begin() skip the block
     and the slot transmits nothing;
   - background (amyx API 4): MDT's background() (API 4, from loop()).
   The amyx descriptor is used only through its pointers: no MI header here.
*/
#include "config.h"

#if defined(SYNTH_PLUGINS) && defined(PLUGIN_AMYX_RESONATOR)
#include <new>
#include <math.h>
#include <string.h>
#include "plugin_api.h"
#include "plugin_dsp.h"
#include <amyx_dsp.h>

namespace {

// an MDT parameter: amyx's parameter index, amyx value = offset + MDT value * scale
struct AmyxParam {
  uint8_t index;
  float offset, scale;
};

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
  const mdt_param* params;
  const AmyxParam* map;
  const AmyxFixed* fixed;
  uint8_t num_fixed;
  const AmyxCC* ccs;
  uint8_t num_ccs;
  uint8_t max_parts, part_channels, part_extra_frames;  // amyx's, checked at create()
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
  const AmyxParam& m = a->cfg->map[param];
  a->cfg->dsp->set_param(a->mem, m.index, m.offset + value * m.scale);
}

PLUGIN_CODE int16_t get_amyx(Amyx* a, uint8_t param)
{
  const AmyxParam& m = a->cfg->map[param];
  const float v = a->cfg->dsp->get_param ? a->cfg->dsp->get_param(a->mem, m.index) : 0.0f;
  const mdt_param& p = a->cfg->params[param];
  long i = lroundf((v - m.offset) / m.scale);
  return (int16_t)(i < p.min ? p.min : (i > p.max ? p.max : i));
}

PLUGIN_CODE int amyx_background(void* inst)
{
  Amyx* a = (Amyx*)inst;
  const amyx_dsp_plugin_t* d = a->cfg->dsp;
  return d->api_version >= 4 && d->background ? d->background(a->mem) : 0;
}

PLUGIN_CODE void* amyx_create_fast(const AmyxPlugin* cfg, const mdt_host* host, void* mem, void* fast)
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
    set_amyx(a, i, cfg->params[i].def);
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
      const mdt_param& p = cfg->params[cfg->ccs[i].param];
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
// MDT's name, the literal voice parts (checked against amyx's at create())
#define AMYX_PLUGIN(VAR, CFG, NAME, PARTS, CHANNELS, EXTRA) \
  namespace { \
  const char VAR##_name[] PLUGIN_TABLE = NAME; \
  PLUGIN_CODE size_t VAR##_size(void) { return amyx_instance_size(&CFG); } \
  PLUGIN_CODE size_t VAR##_fast_size(void) { return amyx_fast_size(&CFG); } \
  PLUGIN_CODE void* VAR##_create(const mdt_host* host, void* mem) { return amyx_create_fast(&CFG, host, mem, NULL); } \
  PLUGIN_CODE void* VAR##_create_fast(const mdt_host* host, void* mem, void* fast) { return amyx_create_fast(&CFG, host, mem, fast); } \
  PLUGIN_CODE const mdt_param* VAR##_param(uint8_t index) { return index < CFG.num_params ? &CFG.params[index] : NULL; } \
  } \
  extern const mdt_plugin_desc VAR; \
  const mdt_plugin_desc VAR PLUGIN_TABLE = { \
    MDT_PLUGIN_API, VAR##_name, (uint8_t)(sizeof(CFG##_params) / sizeof(CFG##_params[0])), \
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

const char* const kRingsModels[] = { "Modal", "Sympat", "String", "FM", "SympQ", "StrVrb" };
const char* const kRingsPoly[] = { "1", "2", "4" };
// the chords of polyphony 1 and 2 (with 4 voices modal_res plays two-note
// intervals instead: -Oct, M2, m3, M3, 4th, 5th, M6, m7, M7, Oct, +-Oct)
const char* const kRingsChords[] = { "Oct", "5th", "sus4", "m", "m7", "m9", "m11", "6/9", "M9", "M7", "M" };
const char* const kRingsStereo[] = { "OddEvn", "Mono", "Auto" };
const char* const kRingsNotes[] = { "Mono", "Poly" };

const mdt_param rings_cfg_params[] = {
  { "Structure", 0, 100, 40, "", NULL },
  { "Brightness", 0, 100, 50, "", NULL },
  { "Damping", 0, 100, 50, "", NULL },
  { "Position", 0, 100, 50, "", NULL },
  { "Model", 0, 5, 0, NULL, kRingsModels },
  { "Poly", 0, 2, 2, NULL, kRingsPoly },        // 4 voices: chords play polyphonically
  { "Chord", 0, 10, 0, NULL, kRingsChords },
  { "Coarse", -48, 48, 0, "st", NULL },
  { "Level", 0, 100, 100, "", NULL },
  { "Stereo", 0, 2, 1, NULL, kRingsStereo },   // Mono: the odd / even outputs summed (until a slot feeds two mono strips)
  { "Notes", 0, 1, 1, NULL, kRingsNotes },      // Poly: each note-on strums a voice of its own, with velocity
};
const AmyxParam rings_cfg_map[] = {
  { R_STRUCTURE, 0, 0.01f }, { R_BRIGHTNESS, 0, 0.01f }, { R_DAMPING, 0, 0.01f }, { R_POSITION, 0, 0.01f },
  { R_MODEL, 0, 1 }, { R_POLY, 0, 1 }, { R_CHORD, 0, 1 }, { R_COARSE, 0, 1 },
  { R_LEVEL, 0, 0.01f }, { R_STEREO, 0, 1 }, { R_NOTE_MODE, 0, 1 },
};
static_assert(sizeof(rings_cfg_map) / sizeof(rings_cfg_map[0]) == sizeof(rings_cfg_params) / sizeof(rings_cfg_params[0]),
              "a mapping per parameter");
// a synth slot: the internal exciter, strummed by notes, added to the (zeroed) DAC busses
const AmyxFixed rings_cfg_fixed[] = { { R_EXCITER, 2 }, { R_STRUM, 0 }, { R_ROUTE, 0 } };
const AmyxCC rings_cfg_ccs[] = { { 1, 1 }, { 7, 8 }, { 71, 2 }, { 74, 1 }, { 75, 0 }, { 76, 3 } };

const AmyxPlugin rings_cfg = {
  &amyx_dsp_plugin_modal_res,
  sizeof(rings_cfg_params) / sizeof(rings_cfg_params[0]), rings_cfg_params, rings_cfg_map,
  rings_cfg_fixed, sizeof(rings_cfg_fixed) / sizeof(rings_cfg_fixed[0]),
  rings_cfg_ccs, sizeof(rings_cfg_ccs) / sizeof(rings_cfg_ccs[0]),
  4, 2, 15
};
}

AMYX_PLUGIN(plugin_amyx_resonator, rings_cfg, "Resonator", 4, 2, 15);
#endif
