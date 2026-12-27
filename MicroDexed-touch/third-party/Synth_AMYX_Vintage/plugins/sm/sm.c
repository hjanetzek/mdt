/* sm -- SM: the divide-down string ensemble of Michi71's PicoVintageSynthCollection (PicoFaceSM,
 * third_party/PicoFaceSM), rebuilt from the schematics of a 1970s string machine: one master
 * oscillator divided down to every key (no voices: all 49 keys can sound, phase-locked), a gate
 * and sustain circuit per key, string and brass registers filtered per keyboard group, a
 * monophonic bass section (16' / 8', lowest note), the three-line BBD ensemble with its tremolo
 * and chorus oscillators, and a phaser (a later remake's addition).
 *
 * The amyx side (sm_engine.cpp holds the engine):
 *   - parameters: the engine's 26 in its order, in natural units (switches, %, s, Hz, semitones:
 *     the ranges of the engine's own display), plus keys (the most keys sounding at once, 1..49:
 *     past it a new key takes the furthest-decayed releasing key's gate, else the oldest one's).
 *     Groups of at most four.
 *   - presets: the engine's 8 programs (every engine parameter; keys stays as it is);
 *   - MIDI: notes (no velocity: the gate circuit is open or closed; folded into the keyboard's
 *     C2..C6 by octaves, as the instrument), pitch bend (on the master oscillator: every key),
 *     program change (the presets, modulo 8), the instrument's CC map through midi() (7 volume,
 *     64 sustain, 72 / 73 sustain / crescendo, 74 tone, 80..85 and 102..107 the registers, 92
 *     tremolo, 93 ensemble, 94 tune, 95 phaser, 108..119 the rest, 3 shaper; 120, 121, 123);
 *   - any rate: the engine runs at the init rate, its ensemble's lines sized for it (mem_req);
 *   - the engine renders 16-frame blocks (its phaser and keyboard work per block): process()
 *     renders whole blocks and keeps the rest of one for the next call, so the output doesn't
 *     depend on the host's block size;
 *   - silence (is_silent): once no key sounds and the output has stayed below -100 dB for 50 ms,
 *     decided per engine block from the last wake-up; any event or control call wakes it.
 * All state in mem; the engine has no writable statics.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "amyx_dsp.h"
#include "sm_engine.h"

#define SM_PROGRAMS 8
#define SM_QUIET 1e-5f        /* -100 dB */
#define SM_TAIL_S 0.05f       /* quiet this long after the last key: silent */

#define SW(n, d, g) { n, "", 0.0f, 1.0f, d, AMYX_DSP_PARAM_STEPPED, g }
#define PCT(n, d, g) { n, "%", 0.0f, 100.0f, d, 0, g }

/* the amyx parameters (by section, engine_id below): name, unit, min, max, default (program 0, Violin),
 * flags, group */
static const amyx_dsp_param_t params[] = {
    SW("contrabass", 0.0f, "Bass"),
    SW("cello", 0.0f, "Bass"),
    PCT("bass_volume", 70.0f, "Bass"),
    SW("viola", 0.0f, "Registers"),
    SW("violin", 1.0f, "Registers"),
    SW("trumpet", 0.0f, "Registers"),
    SW("horn", 0.0f, "Registers"),
    { "crescendo", "s", 0.005f, 1.5f, 0.0139589f, AMYX_DSP_PARAM_LOG, "Output" },
    { "sustain", "s", 0.02f, 4.0f, 0.127759f, AMYX_DSP_PARAM_LOG, "Output" },
    PCT("volume", 80.0f, "Output"),
    { "tune", "st", -1.0f, 1.0f, 0.0f, 0, "Output" },
    SW("ensemble", 1.0f, "Ensemble"),
    { "ensemble_tone", "Hz", 2941.5f, 11766.0f, 3881.33f, AMYX_DSP_PARAM_LOG, "Ensemble" },
    PCT("ensemble_width", 70.0f, "Ensemble"),
    { "tremolo_rate", "Hz", 3.0f, 9.0f, 5.8302f, 0, "Modulation" },
    PCT("tremolo_depth", 10.0f, "Modulation"),
    { "chorus_rate", "Hz", 0.3f, 0.9f, 0.5805f, 0, "Modulation" },
    PCT("chorus_depth", 90.55f, "Modulation"),
    SW("phaser", 0.0f, "Phaser"),
    { "phaser_rate", "Hz", 0.05f, 8.0f, 0.177828f, AMYX_DSP_PARAM_LOG, "Phaser" },
    PCT("phaser_color", 50.0f, "Phaser"),
    { "tone_lowpass", "st", -20.0f, 60.0f, 5.2f, 0, "Voicing" },
    { "tone_highpass", "st", -20.0f, 60.0f, 12.2f, 0, "Voicing" },
    { "tone_shelf", "st", -20.0f, 60.0f, 24.8f, 0, "Voicing" },
    { "formant", "st", -20.0f, 60.0f, 16.4f, 0, "Voicing" },
    PCT("shaper", 100.0f, "Keys"),
    { "keys", "", 1.0f, 49.0f, 49.0f, AMYX_DSP_PARAM_STEPPED, "Keys" },
};
#undef SW
#undef PCT

#define P_NUM (sizeof(params) / sizeof(params[0]))
/* the engine's 26, plus keys */
typedef char sm_count_check[P_NUM == SM_ENGINE_PARAMS + 1 ? 1 : -1];

/* the engine's parameter of each amyx parameter (SolinaParam, SM_ENGINE_KEYS): the panel's
 * sections, so the groups are consecutive */
static const uint8_t engine_id[P_NUM] = {
    0, 1, 6,                 /* bass */
    2, 3, 4, 5,              /* registers */
    7, 8, 9, 10,             /* output */
    11, 16, 17,              /* ensemble */
    12, 13, 14, 15,          /* modulation */
    18, 19, 20,              /* phaser */
    21, 22, 23, 24,          /* voicing */
    25, SM_ENGINE_KEYS,      /* keys */
};

static const amyx_dsp_param_info_t param_info[P_NUM] = {
    { "Contrabass 16'", "Contrabas", NULL, 0 },
    { "Cello 8'", "Cello", NULL, 0 },
    { "Bass Volume", "Bass Vol", NULL, 0 },
    { "Viola 8'", "Viola", NULL, 0 },
    { "Violin 4'", "Violin", NULL, 0 },
    { "Trumpet 8'", "Trumpet", NULL, 0 },
    { "Horn 4'", "Horn", NULL, 0 },
    { "Crescendo", "Crescendo", NULL, 0 },
    { "Sustain", "Sustain", NULL, 0 },
    { "Volume", "Volume", NULL, 0 },
    { "Tune", "Tune", NULL, 0 },
    { "Ensemble", "Ensemble", NULL, 0 },
    { "Ensemble Tone", "Ens Tone", NULL, 0 },
    { "Ensemble Width", "Ens Width", NULL, 0 },
    { "Tremolo Rate", "Trem Rate", NULL, 0 },
    { "Tremolo Depth", "Trem Dpth", NULL, 0 },
    { "Chorus Rate", "Chor Rate", NULL, 0 },
    { "Chorus Depth", "Chor Dpth", NULL, 0 },
    { "Phaser", "Phaser", NULL, 0 },
    { "Phaser Rate", "Phas Rate", NULL, 0 },
    { "Phaser Colour", "Phas Col", NULL, 0 },
    { "Tone Lowpass", "Tone LP", NULL, 0 },
    { "Tone Highpass", "Tone HP", NULL, 0 },
    { "Tone Shelf", "Tone Shelf", NULL, 0 },
    { "Formant", "Formant", NULL, 0 },
    { "Shaper", "Shaper", NULL, 0 },
    { "Keys", "Keys", NULL, 0 },
};

typedef struct {
    void *eng;            /* the engine, after this header in mem */
    uint32_t tail;        /* quiet frames before sleeping (multiples of SM_ENGINE_CHUNK) */
    uint32_t quiet;       /* quiet frames so far (whole blocks) */
    uint32_t avail;       /* frames of buf[] not yet output */
    int sleep_next;       /* sleep once buf[] is out (the block that decided it is quiet) */
    int sleeping;         /* silent until the next event: process() renders nothing */
    float l[SM_ENGINE_CHUNK], r[SM_ENGINE_CHUNK];   /* the engine's last block */
} sm_t;

#define SM_HDR ((sizeof(sm_t) + 15u) & ~(size_t)15u)

static amyx_dsp_mem_req_t sm_mem_req(float sr, uint32_t max_block)
{
    (void)max_block;
    amyx_dsp_mem_req_t r = { SM_HDR + sm_engine_bytes(sr), 0 };
    return r;
}

/* an event or control call: render again (a new quiet count from here) */
static void sm_wake(sm_t *s)
{
    s->sleep_next = 0;
    if (!s->sleeping)
        return;
    s->sleeping = 0;
    s->quiet = 0;
}

static float sm_clamp(uint32_t i, float v)
{
    const amyx_dsp_param_t *q = &params[i];
    if (v < q->min) v = q->min;
    if (v > q->max) v = q->max;
    if (q->flags & AMYX_DSP_PARAM_STEPPED) v = roundf(v);
    return v;
}

static void sm_set_param(void *mem, uint32_t i, float v)
{
    sm_t *s = (sm_t *)mem;
    if (i >= P_NUM) return;
    sm_engine_set(s->eng, engine_id[i], sm_clamp(i, v));
    sm_wake(s);
}

static float sm_get_param(void *mem, uint32_t i)
{
    const sm_t *s = (const sm_t *)mem;
    return i < P_NUM ? sm_engine_get(s->eng, engine_id[i]) : 0.0f;
}

static void sm_param_str(void *mem, uint32_t i, float v, char *buf, uint32_t len)
{
    (void)mem;   /* (MDT calls it without an instance) */
    if (!len) return;
    int kind;
    float lo, hi;
    if (i >= P_NUM || !sm_engine_range(engine_id[i], &kind, &lo, &hi)) { buf[0] = 0; return; }
    v = sm_clamp(i, v);
    const char *unit = params[i].unit;
    if (kind == SM_K_SWITCH)
        snprintf(buf, len, "%s", v >= 0.5f ? "on" : "off");
    else if (kind == SM_K_KEYS || kind == SM_K_PCT)
        snprintf(buf, len, "%d%s", (int)lroundf(v), unit);
    else if (unit[0] == 's')
        snprintf(buf, len, v < 1.0f ? "%.0f ms" : "%.2f s", (double)(v < 1.0f ? v * 1000.0f : v));
    else if (unit[0] == 'H')
        snprintf(buf, len, v < 100.0f ? "%.2f Hz" : "%.0f Hz", (double)v);
    else {   /* semitones */
        if (v > -0.005f && v < 0.005f) v = 0.0f;   /* no "-0.0" */
        snprintf(buf, len, lo > -2.0f ? "%+.2f st" : "%+.1f st", (double)v);
    }
}

/* the C table against the engine's ranges (a drifted table fails init) */
static int sm_table_ok(void)
{
    if (sm_engine_programs() != SM_PROGRAMS) return 0;
    for (uint32_t i = 0; i < P_NUM; i++) {
        const amyx_dsp_param_t *q = &params[i];
        int kind;
        float lo, hi;
        if (!sm_engine_range(engine_id[i], &kind, &lo, &hi)) return 0;
        const int stepped = (q->flags & AMYX_DSP_PARAM_STEPPED) != 0;
        const int log = (q->flags & AMYX_DSP_PARAM_LOG) != 0;
        if (q->min != lo || q->max != hi) return 0;
        if (stepped != (kind == SM_K_SWITCH || kind == SM_K_KEYS)) return 0;
        if (log != (kind == SM_K_LOG)) return 0;
    }
    return 1;
}

static int sm_init(void *mem, void *fast_mem, float sr, uint32_t max_block)
{
    (void)fast_mem; (void)max_block;
    sm_t *s = (sm_t *)mem;
    if (!sm_table_ok()) return -1;
    memset(s, 0, sizeof(*s));
    s->eng = sm_engine_init((char *)mem + SM_HDR, sr);
    s->tail = (uint32_t)(SM_TAIL_S * sr / (float)SM_ENGINE_CHUNK + 0.5f) * SM_ENGINE_CHUNK;
    for (uint32_t i = 0; i < P_NUM; i++)   /* the declared defaults (program 0, rounded) */
        sm_engine_set(s->eng, engine_id[i], params[i].def);
    return 0;
}

static void sm_reset(void *mem)
{
    sm_t *s = (sm_t *)mem;
    sm_engine_reset(s->eng);
    sm_wake(s);
}

static void sm_note_on(void *mem, uint8_t note, float vel)
{
    (void)vel;
    sm_t *s = (sm_t *)mem;
    sm_engine_note_on(s->eng, note);
    sm_wake(s);
}

static void sm_note_off(void *mem, uint8_t note)
{
    sm_t *s = (sm_t *)mem;
    sm_engine_note_off(s->eng, note);
    sm_wake(s);
}

static void sm_all_notes_off(void *mem)
{
    sm_t *s = (sm_t *)mem;
    sm_engine_all_notes_off(s->eng);
    sm_wake(s);
}

static void sm_pitch_bend(void *mem, float semitones)
{
    sm_t *s = (sm_t *)mem;
    sm_engine_bend(s->eng, semitones);
    sm_wake(s);
}

static void sm_midi(void *mem, const uint8_t *msg, uint32_t len)
{
    sm_t *s = (sm_t *)mem;
    if (len >= 3 && (msg[0] & 0xF0) == 0xB0) {
        sm_engine_cc(s->eng, msg[1] & 0x7F, msg[2] & 0x7F);
        sm_wake(s);
    } else if (len >= 2 && (msg[0] & 0xF0) == 0xC0) {   /* program change, modulo 8 as the instrument */
        sm_engine_program(s->eng, (uint32_t)(msg[1] & 0x7F) % SM_PROGRAMS);
        sm_wake(s);
    }
}

static const char *sm_preset_name(uint32_t i)
{
    return sm_engine_program_name(i);
}

static void sm_load_preset(void *mem, uint32_t i)
{
    sm_t *s = (sm_t *)mem;
    if (i >= SM_PROGRAMS) return;
    sm_engine_program(s->eng, i);
    sm_wake(s);
}

static void sm_process(void *mem, amyx_dsp_io_t *io)
{
    sm_t *s = (sm_t *)mem;
    if (s->sleeping) return;
    float *L = io->out[AMYX_DSP_OUT_DAC_L], *R = io->out[AMYX_DSP_OUT_DAC_R];
    uint32_t i = 0;
    while (i < io->n) {
        if (!s->avail) {
            if (s->sleep_next) {   /* the quiet block is out */
                s->sleeping = 1;
                s->sleep_next = 0;
                return;
            }
            sm_engine_render(s->eng, s->l, s->r);
            s->avail = SM_ENGINE_CHUNK;
            /* quiet for long enough after the last key? */
            float pk = 0.0f;
            for (uint32_t k = 0; k < SM_ENGINE_CHUNK; k++) {
                const float a = fabsf(s->l[k]), b = fabsf(s->r[k]);
                if (a > pk) pk = a;
                if (b > pk) pk = b;
            }
            if (!sm_engine_active(s->eng) && pk < SM_QUIET) {
                s->quiet += SM_ENGINE_CHUNK;
                if (s->quiet >= s->tail)
                    s->sleep_next = 1;
            } else
                s->quiet = 0;
        }
        const uint32_t o = SM_ENGINE_CHUNK - s->avail;
        uint32_t c = s->avail;
        if (c > io->n - i) c = io->n - i;
        for (uint32_t k = 0; k < c; k++) {
            L[i + k] += s->l[o + k];
            R[i + k] += s->r[o + k];
        }
        s->avail -= c;
        i += c;
    }
    if (!s->avail && s->sleep_next) {   /* sleep now: is_silent() for the next block */
        s->sleeping = 1;
        s->sleep_next = 0;
    }
}

static int sm_is_silent(void *mem, uint32_t n)
{
    (void)n;
    return ((const sm_t *)mem)->sleeping;
}

const amyx_dsp_plugin_t amyx_dsp_plugin_sm = {
    .api_version = AMYX_DSP_API_VERSION,
    .name = "sm",
    .description = "SM: divide-down string ensemble after a 1970s string machine (Michi71's PicoFaceSM)",
    .license = "GPL-3.0-or-later",
    .version = 0x010000,
    .category = AMYX_DSP_CAT_SYNTH,
    .flags = AMYX_DSP_FLAG_NO_CV_IN,
    .num_params = P_NUM,
    .params = params,
    .mem_req = sm_mem_req,
    .init = sm_init,
    .process = sm_process,
    .reset = sm_reset,
    .set_param = sm_set_param,
    .param_str = sm_param_str,
    .note_on = sm_note_on,
    .note_off = sm_note_off,
    .all_notes_off = sm_all_notes_off,
    .pitch_bend = sm_pitch_bend,
    .midi = sm_midi,
    .num_presets = SM_PROGRAMS,
    .preset_name = sm_preset_name,
    .load_preset = sm_load_preset,
    .get_param = sm_get_param,
    .bus_in = AMYX_DSP_BUS_NONE,
    .bus_out = AMYX_DSP_BUS(AMYX_DSP_OUT_DAC_L) | AMYX_DSP_BUS(AMYX_DSP_OUT_DAC_R),
    .is_silent = sm_is_silent,
    .param_info = param_info,
#if AMYX_DSP_API_VERSION >= 10   /* (MDT compiled the vintage plugins against an older amyx_dsp.h) */
    .display_name = "SM",
#endif
};
