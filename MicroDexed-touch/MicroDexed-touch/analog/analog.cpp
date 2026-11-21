#include "config.h"
#include <Audio.h>
#include "template_mixer.hpp"
#include "effect/effect_stereo_panorama.h"
#include "synth_analog.h"
#include "analog.h"

// ANALOG 1 / ANALOG 2 (created in MicroDexed-touch.ino, create_audio_analog_instance)
extern AudioSynthAnalog*            synthAnalog[NUM_ANALOG_INST][NUM_ANALOG];
extern AudioMixer<NUM_ANALOG>*      analog_mixer[NUM_ANALOG_INST];
extern AudioMixer<2>*               analog_mixer_reverb[NUM_ANALOG_INST];
extern AudioEffectStereoPanorama*   analog_stereo_panorama[NUM_ANALOG_INST];
extern analog_t                     analog_osc[NUM_ANALOG_INST];
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

extern float volume_transform(float amp);
extern void analog_synths_sidechain_update(void);   // MicroDexed-touch.ino: sidechain send -> gains, cords

// the settings of one instance into its engine and mixers
FLASHMEM void analog_update_instance(uint8_t inst)
{
    if (inst >= NUM_ANALOG_INST || !analog_mixer[inst]) return;
    const analog_t& o = analog_osc[inst];
    const float norm = sqrtf((float)NUM_ANALOG);
    const float gain = mapfloat(o.sound_intensity, 0, 100, 0.0f, 1.5f) / norm;

    for (uint8_t i = 0; i < NUM_ANALOG; i++) {
        AudioSynthAnalog* s = synthAnalog[inst][i];
        s->set_wave(o.wave);
        s->set_dtn (o.dtn);
        s->set_mix (o.mix);
        s->set_nois(o.nois);
        s->set_cut (o.cut);
        s->set_res (o.res);
        s->set_drv (o.drv);
        s->set_ktr (o.ktr);

        s->set_env(o.env_attack, o.env_decay, o.env_sustain, o.env_release);
        s->set_env_mod(o.env_to_cut, o.env_to_pw);
        s->set_vel(o.vel_to_amp, o.vel_to_cut);

        analog_mixer[inst]->gain(i, gain);
    }

    /* Same linear send curve as Trio. */
    const float send_gain = mapfloat(o.rev_send, 0, 100, 0.0, 1.0);
    analog_mixer_reverb[inst]->gain(0, send_gain);
    analog_mixer_reverb[inst]->gain(1, send_gain);

    analog_stereo_panorama[inst]->panorama(mapfloat(o.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));

    if (global_delay_in_mixer[0])
        global_delay_in_mixer[0]->gain(ANALOG_DELAY_SLOT_N(inst), mapfloat(o.delay_send_1, 0, 100, 0.0, 0.9));
    if (global_delay_in_mixer[1])
        global_delay_in_mixer[1]->gain(ANALOG_DELAY_SLOT_N(inst), mapfloat(o.delay_send_2, 0, 100, 0.0, 0.9));

    analog_synths_sidechain_update();   // master / sidechain share of this instance
}

// all instances (the UI calls this after any change: cheap, page rate)
FLASHMEM void analog_update_all_settings()
{
    for (uint8_t inst = 0; inst < NUM_ANALOG_INST; inst++)
        analog_update_instance(inst);
}

FLASHMEM void analog_update_single_setting() { analog_update_all_settings(); }
FLASHMEM void update_analog_params() { }
