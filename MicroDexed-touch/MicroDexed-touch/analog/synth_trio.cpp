/* synth_trio.cpp — AudioSynthTrio wrapper.
 * Envelope runs per-sample inside the DSP; DSP state is reset the moment the
 * voice becomes fully silent, so the next note-on never picks up a stale
 * filter or prev-sample value (the source of the previous click).
 * License: GPL-3.0-only. */

#include "analog/synth_trio.h"
#include "dsp_basics.h"
#include "analog/trio_engine.h"

FLASHMEM AudioSynthTrio::AudioSynthTrio()
  : AudioStream(0, NULL),
    env_stage(ENV_OFF),
    env_level(0),
    env_att_inc(32767),
    env_dec_inc(32767),
    env_rel_inc(32767),
    env_sus_lvl(0)
{
    memset(&track, 0, sizeof track);
    /* "Nice" start phases — set once here, never reset by noteOn */
    track.v[0].ph[0] = 0;
    track.v[0].ph[1] = 0x1C000000u;
    track.v[0].ph[2] = 0x38000000u;
    track.p[P_E0] = 0;
    track.p[P_E1] = 0;
    track.p[P_E2] = -12;
    track.p[P_E3] = 6;
    track.p[P_E4] = 0;
    track.p[P_E5] = 80;
    track.p[P_E6] = 40;
    track.p[P_E7] = 64;
    track.p[P_E8_ENV_TO_CUT] = 0;
    track.p[P_E9_ENV_TO_PW]  = 0;
}

FLASHMEM void AudioSynthTrio::set_env(uint8_t atk, uint8_t dec, uint8_t sus, uint8_t rel)
{
    const int32_t ENV_MAX = 32767 << 16;

    /* attack  = atk * 4 ms               (unchanged, max 508 ms)
     * decay   = (dec/127)^2 * 3048 ms    (quadratic, 6× old max)
     * release = (rel/127)^3 * 13000 ms   (cubic, halfway between 10 s and 16.1 s) */
    const float DECAY_MS   = 3048.0f;
    const float RELEASE_MS = 13000.0f;

    int64_t sus_q16 = (int64_t)sus * ENV_MAX / 50;
    if (sus_q16 > ENV_MAX) sus_q16 = ENV_MAX;
    env_sus_lvl = (int32_t)sus_q16;

    const int32_t a_samp = ((int32_t)atk * 4 * 44100) / 1000 + 1;

    const float dec_norm = (float)dec / 127.0f;
    const int32_t d_samp = (int32_t)(dec_norm * dec_norm * DECAY_MS * 44.1f) + 1;

    const float rel_norm = (float)rel / 127.0f;
    const int32_t r_samp = (int32_t)(rel_norm * rel_norm * rel_norm * RELEASE_MS * 44.1f) + 1;

    env_att_inc = ENV_MAX / a_samp;                 if (env_att_inc < 1) env_att_inc = 1;
    env_dec_inc = (ENV_MAX - env_sus_lvl) / d_samp; if (env_dec_inc < 1) env_dec_inc = 1;
    env_rel_inc = ENV_MAX / r_samp;                 if (env_rel_inc < 1) env_rel_inc = 1;
}

FLASHMEM void AudioSynthTrio::set_env_mod(uint8_t cut_amt, uint8_t pw_amt) {
    track.p[P_E8_ENV_TO_CUT] = cut_amt;
    track.p[P_E9_ENV_TO_PW]  = pw_amt;
}

void AudioSynthTrio::env_note_on()  { env_stage = ENV_ATTACK; }
void AudioSynthTrio::env_note_off() { env_stage = ENV_RELEASE; }

FLASHMEM int32_t AudioSynthTrio::env_step_block(uint32_t n)
{
    const int32_t ENV_MAX = 32767 << 16;

    for (uint32_t i = 0; i < n; i++) {
        switch (env_stage) {
        case ENV_ATTACK:
            if (env_att_inc >= ENV_MAX - env_level) {
                env_level = ENV_MAX;
                env_stage = ENV_DECAY;
            } else {
                env_level += env_att_inc;
            }
            break;
        case ENV_DECAY:
            if (env_dec_inc >= env_level - env_sus_lvl) {
                env_level = env_sus_lvl;
                env_stage = ENV_SUSTAIN;
            } else {
                env_level -= env_dec_inc;
            }
            break;
        case ENV_SUSTAIN:
            env_level = env_sus_lvl;
            break;
        case ENV_RELEASE:
            if (env_rel_inc >= env_level) {
                env_level = 0;
                env_stage = ENV_OFF;
            } else {
                env_level -= env_rel_inc;
            }
            break;
        case ENV_OFF:
        default:
            env_level = 0;
            break;
        }
    }

    /* Convert Q16.16 → Q15 for the DSP (0..32767). */
    return env_level >> 16;
}

FLASHMEM void AudioSynthTrio::noteOn(uint8_t note) {
    /* No DSP-state reset here: update() resets automatically when the voice
     * was idle, and deliberately preserves state when the voice is still in
     * its release tail (smooth retrigger, no click). */
    track.v[0].note   = note;
    track.v[0].active = 1;
    track.v[0].age   += 1;
    trio_note_on(&track, &track.v[0]);   /* only seeds noise state on first use */
    env_note_on();
}

FLASHMEM void AudioSynthTrio::noteOff() {
    track.v[0].active = 0;
    env_note_off();
}

void AudioSynthTrio::update()
{
    audio_block_t *block = allocate();
    if (!block) return;

    const bool was_busy = isBusy();

    if (!track.v[0].active && !was_busy) {
        track.v[0].s[0] = 0;
        track.v[0].s[1] = 0;
        track.v[0].s[4] = 0;
        track.v[0].s[5] = 0;
        env_level = 0;

        memset(block->data, 0, sizeof block->data);
        transmit(block, 0);
        release(block);
        return;
    }

    /* env_level is Q16.16; the DSP wants Q15 (0..32767). */
    const int32_t env_start = env_level >> 16;
    const int32_t env_end   = env_step_block(CTL);   /* already Q15 */

    const int32_t cut_amt   = (int32_t)track.p[P_E8_ENV_TO_CUT] << 8;
    const int32_t pw_amt    = (int32_t)track.p[P_E9_ENV_TO_PW]  << 8;
    const int32_t cut_start = mulq15(env_start, cut_amt);
    const int32_t pw_mod    = mulq15(env_start, pw_amt);

    vmod_t m;
    memset(&m, 0, sizeof m);
    m.pitch16 = ((int32_t)track.v[0].note) << 4;
    m.inc     = pitch_inc(m.pitch16);
    m.amp0    = env_start;
    m.amp1    = env_end;
    m.cutoff  = cut_start;
    m.shape   = (64 << 8) + pw_mod;
    m.envq15  = env_end;

    int32_t acc[CTL] = { 0 };
    trio_render(&track, &track.v[0], acc, CTL, &m);

    for (int i = 0; i < CTL; i++) {
        int32_t s = acc[i];
        if (s >  32767) s =  32767;
        if (s < -32768) s = -32768;
        block->data[i] = (int16_t)s;
    }
    transmit(block, 0);
    release(block);
}