#include "config.h"
#include <Audio.h>
#include "template_mixer.hpp"
#include "effect/effect_stereo_panorama.h"
#include "analog/synth_trio.h"
#include "trio.h"

extern AudioSynthTrio*              synthTrio[NUM_TRIO];
extern AudioEffectEnvelope*         trio_envelope[NUM_TRIO];
extern AudioMixer<NUM_TRIO>         trio_mixer;
extern AudioMixer<2>                trio_mixer_reverb;
extern AudioEffectStereoPanorama    trio_stereo_panorama;
extern trio_t                       trio_osc;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;

extern float volume_transform(float amp);

FLASHMEM void trio_update_all_settings()
{
    const float norm = sqrtf((float)NUM_TRIO);
    const float gain = mapfloat(trio_osc.sound_intensity, 0, 100, 0.0f, 2.0f) / norm;

    for (uint8_t i = 0; i < NUM_TRIO; i++) {
        synthTrio[i]->set_wave(trio_osc.wave);
        synthTrio[i]->set_int2(trio_osc.int2);
        synthTrio[i]->set_int3(trio_osc.int3);
        synthTrio[i]->set_dtn (trio_osc.dtn);
        synthTrio[i]->set_mode(trio_osc.mode);
        synthTrio[i]->set_cut (trio_osc.cut);
        synthTrio[i]->set_res (trio_osc.res);
        synthTrio[i]->set_pw  (trio_osc.pw);
        synthTrio[i]->set_ktr (trio_osc.ktr);

        synthTrio[i]->set_env(trio_osc.env_attack, trio_osc.env_decay,
                              trio_osc.env_sustain, trio_osc.env_release);
        synthTrio[i]->set_env_mod(trio_osc.env_to_cut, trio_osc.env_to_pw);
        synthTrio[i]->set_vel(trio_osc.vel_to_amp, trio_osc.vel_to_cut);

        trio_mixer.gain(i, gain);
    }

    /* Reverb send — exact Analog pattern: gain on the intermediate mixer. */
    const float send_gain = mapfloat(trio_osc.rev_send, 0, 100, 0.0f, 1.0f);
    trio_mixer_reverb.gain(0, send_gain);
    trio_mixer_reverb.gain(1, send_gain);
    /* Reverb mixer inputs are pass-through (Analog pattern). */
    reverb_mixer_r.gain(REVERB_MIX_CH_TRIO, 1.0);
    reverb_mixer_l.gain(REVERB_MIX_CH_TRIO, 1.0);

    trio_stereo_panorama.panorama(mapfloat(trio_osc.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));

    if (global_delay_in_mixer[0])
        global_delay_in_mixer[0]->gain(TRIO_DELAY_SLOT, mapfloat(trio_osc.delay_send_1, 0, 100, 0.0, 0.9));
    if (global_delay_in_mixer[1])
        global_delay_in_mixer[1]->gain(TRIO_DELAY_SLOT, mapfloat(trio_osc.delay_send_2, 0, 100, 0.0, 0.9));
}

 void trio_update_single_setting() { trio_update_all_settings(); }
 void update_trio_params() { }