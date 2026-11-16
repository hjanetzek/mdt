/* synth_trio.h — AudioSynthTrio class.
 * License: GPL-3.0-only. */

#pragma once
#include <Audio.h>
#include "analog/synth_shared.h"

class AudioSynthTrio : public AudioStream {
public:
    AudioSynthTrio();
    virtual void update();

    void noteOn (uint8_t note, uint8_t velocity = 127);
    void noteOff();

    void set_wave(uint8_t v) { track.p[P_E0] = v; }
    void set_int2(int8_t  v) { track.p[P_E1] = v; }
    void set_int3(int8_t  v) { track.p[P_E2] = v; }
    void set_dtn (uint8_t v) { track.p[P_E3] = v; }
    void set_mode(uint8_t v) { track.p[P_E4] = v; }
    void set_cut (uint8_t v) { track.p[P_E5] = v; }
    void set_res (uint8_t v) { track.p[P_E6] = v; }
    void set_pw  (uint8_t v) { track.p[P_E7] = v; }
    void set_ktr (uint8_t v) { ktr = v; }   /* filter key tracking 0..127, same scale as ANALOG */

    void set_env    (uint8_t atk, uint8_t dec, uint8_t sus, uint8_t rel);
    void set_env_mod(uint8_t cut_amt, uint8_t pw_amt);

    /* Velocity sensitivity, both 0..100 %.
     *   amp_pct: 0 = every note at full level, 100 = level follows velocity strongly
     *   cut_pct: 0 = no effect,  100 = hard notes open the filter a lot */
    void set_vel(uint8_t amp_pct, uint8_t cut_pct);

    /* True while the envelope is attacking / decaying / sustaining / releasing.
     * Voice allocation uses this to prefer slots whose release has fully ended. */
    bool isBusy() const { return env_stage != ENV_OFF; }

private:
    track_t  track;

    enum EnvStage : uint8_t { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };
    EnvStage env_stage;
    int32_t  env_level;      /* 0..32767 Q15 */
    int32_t  env_att_inc;
    int32_t  env_dec_inc;
    int32_t  env_rel_inc;
    int32_t  env_sus_lvl;

    uint8_t  velocity;       /* last note-on velocity, 1..127 */
    uint8_t  vel_amp_pct;    /* 0..100 */
    uint8_t  vel_cut_pct;    /* 0..100 */
    int32_t  vel_gain_cur;
    uint8_t  ktr;            /* filter key tracking 0..127 */   /* Q15 gain applied at the start of the next block */

    int32_t vel_gain_q15() const;
    int32_t vel_cut_offset() const;

    void    env_note_on();
    void    env_note_off();
    int32_t env_step_block(uint32_t n);
};