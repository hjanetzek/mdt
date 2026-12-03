#include "config.h"
#include <Audio.h>
#include "template_mixer.hpp"
#include "effect/effect_stereo_panorama.h"
#include "analog/synth_trio.h"
#include "trio.h"

// TRIO 1 / TRIO 2 (created in MicroDexed-touch.ino, create_audio_trio_instance)
extern AudioSynthTrio*              synthTrio[NUM_TRIO_INST][NUM_TRIO];
extern AudioMixer<NUM_TRIO>*        trio_mixer[NUM_TRIO_INST];
extern AudioMixer<2>*               trio_mixer_reverb[NUM_TRIO_INST];
extern AudioEffectStereoPanorama*   trio_stereo_panorama[NUM_TRIO_INST];
extern trio_t                       trio_osc[NUM_TRIO_INST];
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;

extern float volume_transform(float amp);
extern void analog_synths_sidechain_update(void);   // MicroDexed-touch.ino: sidechain send -> gains, cords

// the settings of one instance into its engine and mixers
FLASHMEM void trio_update_instance(uint8_t inst)
{
    if (inst >= NUM_TRIO_INST || !trio_mixer[inst]) return;
    const trio_t& o = trio_osc[inst];
    const float norm = sqrtf((float)NUM_TRIO);
    const float gain = mapfloat(o.sound_intensity, 0, 100, 0.0f, 2.0f) / norm;

    for (uint8_t i = 0; i < NUM_TRIO; i++) {
        AudioSynthTrio* s = synthTrio[inst][i];
        s->set_wave(o.wave);
        s->set_int2(o.int2);
        s->set_int3(o.int3);
        s->set_dtn (o.dtn);
        s->set_mode(o.mode);
        s->set_cut (o.cut);
        s->set_res (o.res);
        s->set_pw  (o.pw);
        s->set_ktr (o.ktr);

        s->set_env(o.env_attack, o.env_decay, o.env_sustain, o.env_release);
        s->set_env_mod(o.env_to_cut, o.env_to_pw);
        s->set_vel(o.vel_to_amp, o.vel_to_cut);

        trio_mixer[inst]->gain(i, gain);
    }

    /* Reverb send — exact Analog pattern: gain on the intermediate mixer. */
    const float send_gain = mapfloat(o.rev_send, 0, 100, 0.0f, 1.0f);
    trio_mixer_reverb[inst]->gain(0, send_gain);
    trio_mixer_reverb[inst]->gain(1, send_gain);
    /* Reverb mixer inputs are pass-through (Analog pattern). */
    reverb_mixer_r.gain(REVERB_MIX_CH_TRIO_N(inst), 1.0);
    reverb_mixer_l.gain(REVERB_MIX_CH_TRIO_N(inst), 1.0);

    trio_stereo_panorama[inst]->panorama(mapfloat(o.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));

    if (global_delay_in_mixer[0])
        global_delay_in_mixer[0]->gain(TRIO_DELAY_SLOT_N(inst), mapfloat(o.delay_send_1, 0, 100, 0.0, 0.9));
    if (global_delay_in_mixer[1])
        global_delay_in_mixer[1]->gain(TRIO_DELAY_SLOT_N(inst), mapfloat(o.delay_send_2, 0, 100, 0.0, 0.9));

    analog_synths_sidechain_update();   // master / sidechain share of this instance
}

// all instances (the UI calls this after any change: cheap, page rate)
FLASHMEM void trio_update_all_settings()
{
    for (uint8_t inst = 0; inst < NUM_TRIO_INST; inst++)
        trio_update_instance(inst);
}

 void trio_update_single_setting() { trio_update_all_settings(); }
 void update_trio_params() { }
