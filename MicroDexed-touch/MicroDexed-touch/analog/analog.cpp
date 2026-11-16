#include "config.h"
#include <Audio.h>
#include "template_mixer.hpp"
#include "effect/effect_stereo_panorama.h"
#include "synth_analog.h"
#include "analog.h"

extern AudioSynthAnalog*            synthAnalog[NUM_ANALOG];
extern AudioEffectEnvelope*         analog_envelope[NUM_ANALOG];
extern AudioMixer<NUM_ANALOG>       analog_mixer;
extern AudioMixer<2>                analog_mixer_reverb;
extern AudioEffectStereoPanorama    analog_stereo_panorama;
extern analog_t                     analog_osc;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

extern float volume_transform(float amp);

FLASHMEM void analog_update_all_settings()
{
    const float norm = sqrtf((float)NUM_ANALOG);
    const float gain = mapfloat(analog_osc.sound_intensity, 0, 100, 0.0f, 1.5f) / norm;

    for (uint8_t i = 0; i < NUM_ANALOG; i++) {
        synthAnalog[i]->set_wave(analog_osc.wave);
        synthAnalog[i]->set_dtn (analog_osc.dtn);
        synthAnalog[i]->set_mix (analog_osc.mix);
        synthAnalog[i]->set_nois(analog_osc.nois);
        synthAnalog[i]->set_cut (analog_osc.cut);
        synthAnalog[i]->set_res (analog_osc.res);
        synthAnalog[i]->set_drv (analog_osc.drv);
        synthAnalog[i]->set_ktr (analog_osc.ktr);

        synthAnalog[i]->set_env(analog_osc.env_attack, analog_osc.env_decay,
                                analog_osc.env_sustain, analog_osc.env_release);
        synthAnalog[i]->set_env_mod(analog_osc.env_to_cut, analog_osc.env_to_pw);
        synthAnalog[i]->set_vel(analog_osc.vel_to_amp, analog_osc.vel_to_cut);

        analog_mixer.gain(i, gain);
    }

    /* Same linear send curve as Trio. */
    const float send_gain = mapfloat(analog_osc.rev_send, 0, 100, 0.0, 1.0);
    analog_mixer_reverb.gain(0, send_gain);
    analog_mixer_reverb.gain(1, send_gain);

    analog_stereo_panorama.panorama(mapfloat(analog_osc.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));

    if (global_delay_in_mixer[0])
        global_delay_in_mixer[0]->gain(ANALOG_DELAY_SLOT, mapfloat(analog_osc.delay_send_1, 0, 100, 0.0, 0.9));
    if (global_delay_in_mixer[1])
        global_delay_in_mixer[1]->gain(ANALOG_DELAY_SLOT, mapfloat(analog_osc.delay_send_2, 0, 100, 0.0, 0.9));
}

FLASHMEM void analog_update_single_setting() { analog_update_all_settings(); }
FLASHMEM void update_analog_params() { }