/* md -- MD: the monophonic three-oscillator ladder synth of Michi71's PicoVintageSynthCollection
 * (PicoFaceMD, third_party/PicoFaceMD), modelled on a 1970s monosynth from its manuals and
 * schematics: three oscillators, noise, the feedback path, a 24 dB transistor ladder, two
 * contours, glide, the modulation mix; one voice with note priority and single / multiple
 * trigger. Its effects section follows the voice: two slots, each off, chorus, delay or reverb.
 *
 * The amyx side (md_engine.cpp holds the engine):
 *   - parameters: the engine's 62 (kMoogParams) in the panel's order and units (knobs 0..10, Tune
 *     -5..+5, Cutoff -4..+4, Frequency -7..+7, switches, rotary switches by position), less the
 *     bend range (the host's: amyx bends in semitones; the engine's range stays at its most, 12),
 *     plus delay_reverb (the delay and reverb slots on or off, off by default: hosts have their
 *     own; the chorus is not affected). Groups of at most four, as the panel's sections.
 *   - presets: the engine's 25 programs (each a whole panel; delay_reverb stays as it is);
 *   - MIDI: notes (no velocity: the original's keyboard is a gate), pitch bend, program change
 *     (the presets), the engine's CC table through midi() (CC 1 mod wheel, 5/65 glide, 7 volume, 71 emphasis, 74 cutoff, ...;
 *     64 sustain, 121 reset controllers), CC 20 (the engine's bend range) ignored;
 *   - any rate: the engine runs at the init rate, its effects' lines sized for it (mem_req);
 *   - silence (is_silent): once the voice has ended and the output has stayed below -100 dB for
 *     50 ms (1.5 s while an effect runs), decided on a 16-frame grid that starts at the last
 *     wake-up, so it doesn't depend on the host's block size; any event or control call wakes it.
 * All state in mem; the engine has no writable statics.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "amyx_dsp.h"
#include "md_engine.h"

#define MD_PROGRAMS 25
#define MD_QUIET 1e-5f        /* -100 dB */
#define MD_TAIL_S 0.05f       /* quiet this long after the voice ends: silent */
#define MD_TAIL_FX_S 1.5f     /* the same with an effect running (the delay's 750 ms) */

/* the amyx parameters: name, unit, min, max, default (program 0, Fat Bass), flags, group */
#define KNOB(n, d, g) { n, "", 0.0f, 10.0f, d, 0, g }
#define BIP(n, s, d, g) { n, "", -(s), s, d, 0, g }
#define SW(n, d, g) { n, "", 0.0f, 1.0f, d, AMYX_DSP_PARAM_STEPPED, g }
#define ROT(n, k, d, g) { n, "", 0.0f, (float)((k) - 1), d, AMYX_DSP_PARAM_STEPPED, g }

static const amyx_dsp_param_t params[] = {
    BIP("tune", 5.0f, 0.0f, "Control"),
    KNOB("glide", 1.8f, "Control"),
    SW("glide_on", 0.0f, "Control"),
    KNOB("mod_mix", 0.0f, "Control"),
    KNOB("mod_wheel", 0.0f, "Modulation"),
    SW("osc_mod", 0.0f, "Modulation"),
    SW("osc3_kbd", 1.0f, "Modulation"),
    ROT("osc1_range", 6, 2.0f, "Osc 1"),
    ROT("osc1_wave", 6, 2.0f, "Osc 1"),
    ROT("osc2_range", 6, 2.0f, "Osc 2"),
    BIP("osc2_freq", 7.0f, 0.42f, "Osc 2"),
    ROT("osc2_wave", 6, 2.0f, "Osc 2"),
    ROT("osc3_range", 6, 1.0f, "Osc 3"),
    BIP("osc3_freq", 7.0f, -0.42f, "Osc 3"),
    ROT("osc3_wave", 6, 2.0f, "Osc 3"),
    KNOB("osc1_level", 8.5f, "Mixer 1"),
    SW("osc1_on", 1.0f, "Mixer 1"),
    KNOB("osc2_level", 7.5f, "Mixer 1"),
    SW("osc2_on", 1.0f, "Mixer 1"),
    KNOB("osc3_level", 6.0f, "Mixer 2"),
    SW("osc3_on", 1.0f, "Mixer 2"),
    KNOB("noise_level", 0.0f, "Mixer 2"),
    SW("noise_on", 0.0f, "Mixer 2"),
    ROT("noise_color", 2, 0.0f, "Mixer 3"),
    KNOB("feedback_level", 0.0f, "Mixer 3"),
    SW("feedback_on", 0.0f, "Mixer 3"),
    BIP("cutoff", 4.0f, -1.6f, "Filter"),
    KNOB("emphasis", 4.2f, "Filter"),
    KNOB("contour", 5.5f, "Filter"),
    SW("filter_mod", 0.0f, "Filter"),
    SW("kbd_ctrl_1", 1.0f, "Kbd Ctrl"),
    SW("kbd_ctrl_2", 0.0f, "Kbd Ctrl"),
    KNOB("filter_attack", 0.2f, "Filter Env"),
    KNOB("filter_decay", 3.0f, "Filter Env"),
    KNOB("filter_sustain", 1.0f, "Filter Env"),
    KNOB("loud_attack", 0.2f, "Loud Env"),
    KNOB("loud_decay", 3.5f, "Loud Env"),
    KNOB("loud_sustain", 8.5f, "Loud Env"),
    SW("decay_sw", 1.0f, "Loud Env"),
    KNOB("volume", 8.0f, "Output"),
    SW("a440", 0.0f, "Output"),
    KNOB("drive", 4.5f, "Voicing"),
    KNOB("drift", 3.5f, "Voicing"),
    KNOB("tone", 7.5f, "Voicing"),
    ROT("priority", 3, 0.0f, "Keyboard"),
    ROT("trigger", 2, 0.0f, "Keyboard"),
    ROT("octave", 5, 2.0f, "Keyboard"),
    ROT("fx_slot_a", 4, 0.0f, "FX"),
    ROT("fx_slot_b", 4, 0.0f, "FX"),
    SW("delay_reverb", 0.0f, "FX"),
    KNOB("chorus_rate", 3.5f, "Chorus"),
    KNOB("chorus_depth", 5.0f, "Chorus"),
    KNOB("chorus_mix", 5.0f, "Chorus"),
    KNOB("chorus_feedback", 0.0f, "Chorus"),
    KNOB("delay_time", 4.5f, "Delay"),
    KNOB("delay_feedback", 3.5f, "Delay"),
    KNOB("delay_mix", 3.0f, "Delay"),
    KNOB("delay_tone", 6.0f, "Delay"),
    KNOB("reverb_size", 6.0f, "Reverb"),
    KNOB("reverb_damping", 3.5f, "Reverb"),
    KNOB("reverb_mix", 3.0f, "Reverb"),
    KNOB("reverb_width", 10.0f, "Reverb"),
};
#undef KNOB
#undef BIP
#undef SW
#undef ROT

#define P_NUM (sizeof(params) / sizeof(params[0]))
#define P_DELAY_REVERB 49
/* the engine's 62, less the bend range, plus delay_reverb */
typedef char md_count_check[P_NUM == MD_ENGINE_PARAMS ? 1 : -1];

/* the engine's parameter of each amyx parameter (MoogParam; 7, the bend range, left out) */
static const uint8_t engine_id[P_NUM] = {
    0, 1, 2, 3, 4, 5, 6,                     /* controllers */
    8, 9, 10, 11, 12, 13, 14, 15,            /* oscillator bank */
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,   /* mixer */
    27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39,   /* modifiers */
    40, 41,                                  /* output */
    42, 43, 44, 45, 46, 47,                  /* voicing */
    48, 49, MD_ENGINE_DELAY_REVERB,          /* effects */
    50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61,
};

static const amyx_dsp_param_info_t param_info[P_NUM] = {
    { "Tune", "Tune", NULL, 0 },
    { "Glide", "Glide", NULL, 0 },
    { "Glide Switch", "Glide Sw", NULL, 0 },
    { "Mod Mix", "Mod Mix", NULL, 0 },
    { "Mod Wheel", "Mod Wheel", NULL, 0 },
    { "Osc Modulation", "Osc Mod", NULL, 0 },
    { "Osc 3 Keyboard", "Osc3 Kbd", NULL, 0 },
    { "Osc 1 Range", "O1 Range", NULL, 0 },
    { "Osc 1 Wave", "O1 Wave", NULL, 0 },
    { "Osc 2 Range", "O2 Range", NULL, 0 },
    { "Osc 2 Frequency", "O2 Freq", NULL, 0 },
    { "Osc 2 Wave", "O2 Wave", NULL, 0 },
    { "Osc 3 Range", "O3 Range", NULL, 0 },
    { "Osc 3 Frequency", "O3 Freq", NULL, 0 },
    { "Osc 3 Wave", "O3 Wave", NULL, 0 },
    { "Osc 1 Volume", "O1 Volume", NULL, 0 },
    { "Osc 1 On", "O1 On", NULL, 0 },
    { "Osc 2 Volume", "O2 Volume", NULL, 0 },
    { "Osc 2 On", "O2 On", NULL, 0 },
    { "Osc 3 Volume", "O3 Volume", NULL, 0 },
    { "Osc 3 On", "O3 On", NULL, 0 },
    { "Noise Volume", "Noise Vol", NULL, 0 },
    { "Noise On", "Noise On", NULL, 0 },
    { "Noise Colour", "Noise Col", NULL, 0 },
    { "Feedback Volume", "Feedback", NULL, 0 },
    { "Feedback On", "Fdbk On", NULL, 0 },
    { "Cutoff", "Cutoff", NULL, 0 },
    { "Emphasis", "Emphasis", NULL, 0 },
    { "Contour Amount", "Contour", NULL, 0 },
    { "Filter Mod", "Filter Mod", NULL, 0 },
    { "Keyboard Ctrl 1", "Kbd Ctrl 1", NULL, 0 },
    { "Keyboard Ctrl 2", "Kbd Ctrl 2", NULL, 0 },
    { "Filter Attack", "F Attack", NULL, 0 },
    { "Filter Decay", "F Decay", NULL, 0 },
    { "Filter Sustain", "F Sustain", NULL, 0 },
    { "Loudness Attack", "L Attack", NULL, 0 },
    { "Loudness Decay", "L Decay", NULL, 0 },
    { "Loudness Sustain", "L Sustain", NULL, 0 },
    { "Decay Switch", "Decay Sw", NULL, 0 },
    { "Volume", "Volume", NULL, 0 },
    { "A-440 Tone", "A-440", NULL, 0 },
    { "Drive", "Drive", NULL, 0 },
    { "Drift", "Drift", NULL, 0 },
    { "Tone", "Tone", NULL, 0 },
    { "Note Priority", "Priority", NULL, 0 },
    { "Trigger", "Trigger", NULL, 0 },
    { "Octave", "Octave", NULL, 0 },
    { "FX Slot A", "FX Slot A", NULL, 0 },
    { "FX Slot B", "FX Slot B", NULL, 0 },
    { "Delay+Reverb", "Dly+Rev", NULL, 0 },
    { "Chorus Rate", "Ch Rate", NULL, 0 },
    { "Chorus Depth", "Ch Depth", NULL, 0 },
    { "Chorus Mix", "Ch Mix", NULL, 0 },
    { "Chorus Feedback", "Ch Fdbk", NULL, 0 },
    { "Delay Time", "Dly Time", NULL, 0 },
    { "Delay Feedback", "Dly Fdbk", NULL, 0 },
    { "Delay Mix", "Dly Mix", NULL, 0 },
    { "Delay Tone", "Dly Tone", NULL, 0 },
    { "Reverb Size", "Rev Size", NULL, 0 },
    { "Reverb Damping", "Rev Damp", NULL, 0 },
    { "Reverb Mix", "Rev Mix", NULL, 0 },
    { "Reverb Width", "Rev Width", NULL, 0 },
};

typedef struct {
    void *eng;            /* the Moog object, after this header in mem */
    uint32_t tail, tail_fx;   /* quiet frames before sleeping (multiples of MD_ENGINE_CHUNK) */
    uint32_t phase;       /* frames into the current grid chunk */
    uint32_t quiet;       /* quiet frames so far (whole chunks) */
    float peak;           /* the current chunk's peak so far */
    int sleeping;         /* silent until the next event: process() renders nothing */
} md_t;

#define MD_HDR ((sizeof(md_t) + 15u) & ~(size_t)15u)

static amyx_dsp_mem_req_t md_mem_req(float sr, uint32_t max_block)
{
    (void)max_block;
    amyx_dsp_mem_req_t r = { MD_HDR + md_engine_bytes(sr), 0 };
    return r;
}

/* an event or control call: render again (the grid restarts here) */
static void md_wake(md_t *s)
{
    if (!s->sleeping)
        return;
    s->sleeping = 0;
    s->phase = 0;
    s->quiet = 0;
    s->peak = 0.0f;
}

static float md_clamp(uint32_t i, float v)
{
    const amyx_dsp_param_t *q = &params[i];
    if (v < q->min) v = q->min;
    if (v > q->max) v = q->max;
    if (q->flags & AMYX_DSP_PARAM_STEPPED) v = roundf(v);
    return v;
}

static void md_set_param(void *mem, uint32_t i, float v)
{
    md_t *s = (md_t *)mem;
    if (i >= P_NUM) return;
    md_engine_set(s->eng, engine_id[i], md_clamp(i, v));
    md_wake(s);
}

static float md_get_param(void *mem, uint32_t i)
{
    const md_t *s = (const md_t *)mem;
    return i < P_NUM ? md_engine_get(s->eng, engine_id[i]) : 0.0f;
}

static void md_param_str(void *mem, uint32_t i, float v, char *buf, uint32_t len)
{
    (void)mem;   /* (MDT calls it without an instance) */
    if (!len) return;
    if (i >= P_NUM) { buf[0] = 0; return; }
    const int id = engine_id[i];
    v = md_clamp(i, v);
    const int type = id == MD_ENGINE_DELAY_REVERB ? MD_T_SWITCH : md_engine_type(id);
    if (type == MD_T_SWITCH)
        snprintf(buf, len, "%s", v >= 0.5f ? "on" : "off");
    else if (type == MD_T_ENUM) {
        const char *l = md_engine_label(id, (int)v);
        if (l) snprintf(buf, len, "%s", l);
        else snprintf(buf, len, "%d", (int)v);
    } else if (type == MD_T_BIPOLAR) {
        if (v > -0.05f && v < 0.05f) v = 0.0f;   /* no "-0.0" */
        snprintf(buf, len, "%+.1f", (double)v);
    } else
        snprintf(buf, len, "%.1f", (double)v);
}

/* the C table against the engine's descriptor (a drifted table fails init) */
static int md_table_ok(void)
{
    if (md_engine_programs() != MD_PROGRAMS) return 0;
    for (uint32_t i = 0; i < P_NUM; i++) {
        const int id = engine_id[i];
        const amyx_dsp_param_t *q = &params[i];
        if (id == MD_ENGINE_DELAY_REVERB) {
            if (i != P_DELAY_REVERB) return 0;
            continue;
        }
        const int t = md_engine_type(id);
        const float sc = md_engine_scale(id);
        const int stepped = (q->flags & AMYX_DSP_PARAM_STEPPED) != 0;
        if (id == MD_ENGINE_BEND_RANGE) return 0;
        if (t == MD_T_SWITCH && !(stepped && q->min == 0.0f && q->max == 1.0f)) return 0;
        if (t == MD_T_ENUM && !(stepped && q->min == 0.0f && q->max == (float)(md_engine_steps(id) - 1))) return 0;
        if (t == MD_T_CONT && !(!stepped && q->min == 0.0f && q->max == sc)) return 0;
        if (t == MD_T_BIPOLAR && !(!stepped && q->min == -sc && q->max == sc)) return 0;
    }
    return 1;
}

static int md_init(void *mem, void *fast_mem, float sr, uint32_t max_block)
{
    (void)fast_mem; (void)max_block;
    md_t *s = (md_t *)mem;
    if (!md_table_ok()) return -1;
    memset(s, 0, sizeof(*s));
    s->eng = md_engine_init((char *)mem + MD_HDR, sr);
    const float chunks = sr / (float)MD_ENGINE_CHUNK;
    s->tail = (uint32_t)(MD_TAIL_S * chunks + 0.5f) * MD_ENGINE_CHUNK;
    s->tail_fx = (uint32_t)(MD_TAIL_FX_S * chunks + 0.5f) * MD_ENGINE_CHUNK;
    for (uint32_t i = 0; i < P_NUM; i++)   /* the declared defaults (program 0, rounded) */
        md_engine_set(s->eng, engine_id[i], params[i].def);
    return 0;
}

static void md_reset(void *mem)
{
    md_t *s = (md_t *)mem;
    md_engine_reset(s->eng);
    md_wake(s);
}

static void md_note_on(void *mem, uint8_t note, float vel)
{
    (void)vel;
    md_t *s = (md_t *)mem;
    md_engine_note_on(s->eng, note);
    md_wake(s);
}

static void md_note_off(void *mem, uint8_t note)
{
    md_t *s = (md_t *)mem;
    md_engine_note_off(s->eng, note);
    md_wake(s);
}

static void md_all_notes_off(void *mem)
{
    md_t *s = (md_t *)mem;
    md_engine_all_notes_off(s->eng);
    md_wake(s);
}

static void md_pitch_bend(void *mem, float semitones)
{
    md_t *s = (md_t *)mem;
    md_engine_bend(s->eng, semitones);
    md_wake(s);
}

static void md_midi(void *mem, const uint8_t *msg, uint32_t len)
{
    md_t *s = (md_t *)mem;
    if (len >= 3 && (msg[0] & 0xF0) == 0xB0) {
        md_engine_cc(s->eng, msg[1] & 0x7F, msg[2] & 0x7F);
        md_wake(s);
    } else if (len >= 2 && (msg[0] & 0xF0) == 0xC0 && msg[1] < MD_PROGRAMS) {   /* program change */
        md_engine_program(s->eng, msg[1]);
        md_wake(s);
    }
}

static const char *md_preset_name(uint32_t i)
{
    return md_engine_program_name(i);
}

static void md_load_preset(void *mem, uint32_t i)
{
    md_t *s = (md_t *)mem;
    if (i >= MD_PROGRAMS) return;
    md_engine_program(s->eng, i);
    md_wake(s);
}

static void md_process(void *mem, amyx_dsp_io_t *io)
{
    md_t *s = (md_t *)mem;
    if (s->sleeping) return;
    float *L = io->out[AMYX_DSP_OUT_DAC_L], *R = io->out[AMYX_DSP_OUT_DAC_R];
    uint32_t i = 0;
    while (i < io->n) {
        uint32_t c = MD_ENGINE_CHUNK - s->phase;
        if (c > io->n - i) c = io->n - i;
        float l[MD_ENGINE_CHUNK], r[MD_ENGINE_CHUNK];
        md_engine_render(s->eng, l, r, c);
        float pk = s->peak;
        for (uint32_t k = 0; k < c; k++) {
            L[i + k] += l[k];
            R[i + k] += r[k];
            const float a = fabsf(l[k]), b = fabsf(r[k]);
            if (a > pk) pk = a;
            if (b > pk) pk = b;
        }
        s->peak = pk;
        s->phase += c;
        i += c;
        if (s->phase < MD_ENGINE_CHUNK) continue;
        /* a grid point: quiet for long enough after the voice ended? */
        s->phase = 0;
        if (!md_engine_active(s->eng) && pk < MD_QUIET) {
            s->quiet += MD_ENGINE_CHUNK;
            if (s->quiet >= (md_engine_fx(s->eng) ? s->tail_fx : s->tail)) {
                s->sleeping = 1;
                s->peak = 0.0f;
                return;
            }
        } else
            s->quiet = 0;
        s->peak = 0.0f;
    }
}

static int md_is_silent(void *mem, uint32_t n)
{
    (void)n;
    return ((const md_t *)mem)->sleeping;
}

const amyx_dsp_plugin_t amyx_dsp_plugin_md = {
    .api_version = AMYX_DSP_API_VERSION,
    .name = "md",
    .description = "MD: monophonic three-oscillator ladder synth after a 1970s classic (Michi71's PicoFaceMD)",
    .license = "GPL-3.0-or-later",
    .version = 0x010000,
    .category = AMYX_DSP_CAT_SYNTH,
    .flags = AMYX_DSP_FLAG_NO_CV_IN,
    .num_params = P_NUM,
    .params = params,
    .mem_req = md_mem_req,
    .init = md_init,
    .process = md_process,
    .reset = md_reset,
    .set_param = md_set_param,
    .param_str = md_param_str,
    .note_on = md_note_on,
    .note_off = md_note_off,
    .all_notes_off = md_all_notes_off,
    .pitch_bend = md_pitch_bend,
    .midi = md_midi,
    .num_presets = MD_PROGRAMS,
    .preset_name = md_preset_name,
    .load_preset = md_load_preset,
    .get_param = md_get_param,
    .bus_in = AMYX_DSP_BUS_NONE,
    .bus_out = AMYX_DSP_BUS(AMYX_DSP_OUT_DAC_L) | AMYX_DSP_BUS(AMYX_DSP_OUT_DAC_R),
    .is_silent = md_is_silent,
    .param_info = param_info,
#if AMYX_DSP_API_VERSION >= 10   /* (MDT compiles md against an older amyx_dsp.h) */
    .display_name = "MD",
#endif
};
