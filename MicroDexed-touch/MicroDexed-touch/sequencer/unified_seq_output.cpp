// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_output.cpp : engine output for the firmware
//
//  Routes notes, controllers and FX to the internal instruments and MIDI
//  ports, the same way the old sequencers do (handleNoteOn device codes:
//  0 = internal, 1 = USB host, 2 = DIN, 3 = USB device, 4 = Braids).
// ============================================================================
#include "sequencer/unified_seq_config.h"


#include "sequencer/unified_seq_engine.h"
#include "sequencer/unified_seq_output.h"

#include "synth_dexed.h"
#include "synth_mda_epiano.h"
#include "microsynth.h"
#include "braids.h"
#include "drums.h"
#include "synth_drums/synth_drums_glue.h"
#include "lxr_drums/lxrdrums.h"
#include "plugins/plugins.h"
#include "dexed_sd.h"
#include "template_mixer.hpp"
#include "effect/effect_mono_stereo.h"
#include "effect/effect_stereo_panorama.h"
#include "analog/trio.h"
#include "analog/analog.h"
#include "MIDI.h"
#include "midi_devices.h"      // MAX_USB_MIDI_DEVICES, midiSendRealtime
#ifdef GRANULAR
#include "granular.h"
extern granular_params_t granular_params;
#endif
#ifdef MIDI_DEVICE_USB_HOST
#include <USBHost_t36.h>
extern MIDIDevice* midi_usb_devices[MAX_USB_MIDI_DEVICES];
#endif
#include <math.h>

extern config_t         configuration;
extern AudioSynthDexed* MicroDexed[NUM_DEXED];
extern microsynth_t     microsynth[NUM_MICROSYNTH];
extern braids_t         braids_osc;
extern AudioSynthEPiano ep;
extern multisample_t    msp[NUM_MULTISAMPLES];
extern trio_t           trio_osc[NUM_TRIO_INST];
extern analog_t         analog_osc[NUM_ANALOG_INST];
extern uint8_t          drum_midi_channel;
extern uint8_t          slices_midi_channel;
extern uint8_t          g_drum_fx_override_cmd;
extern uint8_t          g_drum_fx_override_val;

extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];
extern AudioMixer<2> dexed_chorus_mixer_r[NUM_DEXED];
extern AudioMixer<2> dexed_chorus_mixer_l[NUM_DEXED];
extern AudioEffectMonoStereo* dexed_mono2stereo[NUM_DEXED];
extern AudioEffectStereoPanorama ep_stereo_panorama;
extern AudioMixer<2> ep_chorus_mixer_r;
extern AudioMixer<2> ep_chorus_mixer_l;
extern AudioMixer<2> microsynth_mixer_reverb;
extern AudioMixer<2> braids_mixer_reverb;

extern void  handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void  handleControlChangeDevice(byte inChannel, byte inCtrl, byte inValue, byte device);
extern void  handlePitchBendDevice(byte inChannel, int16_t inPitch, byte device);
extern void  handleAfterTouchDevice(byte inChannel, byte inPressure, byte device);
extern void  handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void  handleAfterTouch(byte inChannel, byte inPressure);
extern void  handleAfterTouchPoly(byte inChannel, byte inNumber, byte inVelocity);
extern void  midiPitchBend(int pitch, uint8_t channel, uint8_t device);
extern void  midiControlChange(uint8_t control, uint8_t value, uint8_t channel, uint8_t device);
extern void  set_dexed_delay_level(uint8_t delay_no, uint8_t instance, uint8_t level);
extern void  update_braids_volume(void);
extern float midi_volume_transform(uint8_t midi_amp);
extern float volume_transform(float amp);
extern float get_sample_p_offset(uint8_t sample);
extern void  set_sample_pitch(uint8_t sample, float playbackspeed);

// ---------------------------------------------------------------------------
//  Destination -> MIDI channel + handleNoteOn device code
// ---------------------------------------------------------------------------
static bool useq_resolve(uint8_t dest, uint8_t& ch, uint8_t& dev, bool forNotes) {
  dev = 0;
  if (dest >= USEQ_DEST_USB_BASE && dest < USEQ_DEST_USB_BASE + 16) {
#ifdef MIDI_DEVICE_USB_HOST
    ch = dest - USEQ_DEST_USB_BASE + 1; dev = 1; return true;
#else
    return false;
#endif
  }
  if (dest >= USEQ_DEST_DIN_BASE && dest < USEQ_DEST_DIN_BASE + 16) {
#ifdef MIDI_DEVICE_DIN
    ch = dest - USEQ_DEST_DIN_BASE + 1; dev = 2; return true;
#else
    return false;
#endif
  }
  if (dest >= USEQ_DEST_INT_BASE && dest < USEQ_DEST_INT_BASE + 16) {
    ch = dest - USEQ_DEST_INT_BASE + 1; dev = 3; return true;
  }
  if (dest == USEQ_DEST_CV) { ch = 21; return true; }   // as the old sequencer

  switch (dest) {
  case USEQ_INS_DRUM:    ch = drum_midi_channel; return true;
  case USEQ_INS_SLICES:  ch = slices_midi_channel; return true;
  case USEQ_INS_DX1:     ch = configuration.dexed[0].midi_channel; return true;
  case USEQ_INS_DX2:     ch = configuration.dexed[1].midi_channel; return true;
#if NUM_DEXED > 2
  case USEQ_INS_DX3:     ch = configuration.dexed[2].midi_channel; return true;
#endif
#if NUM_DEXED > 3
  case USEQ_INS_DX4:     ch = configuration.dexed[3].midi_channel; return true;
#endif
  case USEQ_INS_EPIANO:  ch = configuration.epiano.midi_channel; return true;
  case USEQ_INS_MSYNTH1: ch = microsynth[0].midi_channel; return true;
  case USEQ_INS_MSYNTH2: ch = microsynth[1].midi_channel; return true;
  case USEQ_INS_BRAIDS:  ch = braids_osc.midi_channel; if (forNotes) dev = 4; return true;
  case USEQ_INS_MSP1:    ch = msp[0].midi_channel; return true;
  case USEQ_INS_MSP2:    ch = msp[1].midi_channel; return true;
#ifdef GRANULAR
  case USEQ_INS_GRANULAR: ch = granular_params.midi_channel; return true;
#endif
  case USEQ_INS_TRIO:    ch = trio_osc[0].midi_channel; return true;
  case USEQ_INS_TRIO2:   ch = trio_osc[1].midi_channel; return true;
  case USEQ_INS_ANALOG:  ch = analog_osc[0].midi_channel; return true;
  case USEQ_INS_ANALOG2: ch = analog_osc[1].midi_channel; return true;
  case USEQ_INS_SYNTHDRUMS: ch = synth_drums_midi_channel; return true;
#ifdef LXR_DRUMS
  case USEQ_INS_LXRDRUMS: ch = lxrdrums_note_midi_channel; return true;
#endif
  default:
#ifdef SYNTH_PLUGINS
    if (useq_ins_plugin_slot(dest) >= 0) { ch = plugin_slot[useq_ins_plugin_slot(dest)].midi_channel; return true; }
#endif
    return false;
  }
}

// internal instrument of a destination (MidiInstrument, config.h), or
// MIDI_INST_NONE for MIDI ports. The sequencer plays an internal instrument
// through its virtual device: only that instrument sounds, whatever MIDI
// channels the instruments listen to (several may share one, or be OMNI / OFF).
static uint8_t useq_instrument(uint8_t dest) {
  switch (dest) {
  case USEQ_INS_DRUM:    return MIDI_INST_DRUMS;
  case USEQ_INS_SLICES:  return MIDI_INST_SLICES;
  case USEQ_INS_DX1:     return MIDI_INST_DEXED + 0;
  case USEQ_INS_DX2:     return MIDI_INST_DEXED + 1;
#if NUM_DEXED > 2
  case USEQ_INS_DX3:     return MIDI_INST_DEXED + 2;
#endif
#if NUM_DEXED > 3
  case USEQ_INS_DX4:     return MIDI_INST_DEXED + 3;
#endif
  case USEQ_INS_EPIANO:  return MIDI_INST_EPIANO;
  case USEQ_INS_MSYNTH1: return MIDI_INST_MSYNTH + 0;
  case USEQ_INS_MSYNTH2: return MIDI_INST_MSYNTH + 1;
  case USEQ_INS_BRAIDS:  return MIDI_INST_BRAIDS;
  case USEQ_INS_MSP1:    return MIDI_INST_MSP + 0;
  case USEQ_INS_MSP2:    return MIDI_INST_MSP + 1;
#ifdef GRANULAR
  case USEQ_INS_GRANULAR: return MIDI_INST_GRANULAR;
#endif
  case USEQ_INS_TRIO:    return MIDI_INST_TRIO;
  case USEQ_INS_TRIO2:   return MIDI_INST_TRIO2;
  case USEQ_INS_ANALOG:  return MIDI_INST_ANALOG;
  case USEQ_INS_ANALOG2: return MIDI_INST_ANALOG2;
  case USEQ_INS_SYNTHDRUMS: return MIDI_INST_SYNTH_DRUMS;
#ifdef LXR_DRUMS
  case USEQ_INS_LXRDRUMS: return MIDI_INST_LXR_NOTE;
#endif
  case USEQ_DEST_CV:     return MIDI_INST_CV;
  default:
#ifdef SYNTH_PLUGINS
    if (useq_ins_plugin_slot(dest) >= 0) return MIDI_INST_PLUGIN + useq_ins_plugin_slot(dest);
#endif
    return MIDI_INST_NONE;
  }
}

static int8_t useq_dexed_index(uint8_t dest) {
  int8_t i = -1;
  switch (dest) {
  case USEQ_INS_DX1: i = 0; break;
  case USEQ_INS_DX2: i = 1; break;
  case USEQ_INS_DX3: i = 2; break;
  case USEQ_INS_DX4: i = 3; break;
  default: break;
  }
  return (i >= 0 && i < NUM_DEXED) ? i : -1;
}

// ---------------------------------------------------------------------------
//  Manual voice overrides (temporary, never written to the configuration)
// ---------------------------------------------------------------------------
static uint8_t useq_ov_voice[NUM_DEXED];
static uint8_t useq_ov_bank[NUM_DEXED];
static uint8_t useq_ov_pool[NUM_DEXED];
static bool    useq_ov_active[NUM_DEXED];

USEQ_FLASHMEM static void useq_load_voice_keep_config(uint8_t i, uint8_t pool, uint8_t bank, uint8_t voice) {
  const uint8_t sp = configuration.dexed[i].pool;
  const uint8_t sb = configuration.dexed[i].bank;
  const uint8_t sv = configuration.dexed[i].voice;
  load_sd_voice(pool, bank, voice, i);
  configuration.dexed[i].pool = sp;
  configuration.dexed[i].bank = sb;
  configuration.dexed[i].voice = sv;
}

USEQ_FLASHMEM bool useq_voice_override_active(uint8_t dexedIndex) {
  return dexedIndex < NUM_DEXED && useq_ov_active[dexedIndex];
}

// ---------------------------------------------------------------------------
//  Output implementation
// ---------------------------------------------------------------------------
namespace {   // local: all methods are plain functions in flash

  class UseqFirmwareOutput : public UseqOutput {
  public:
    void noteOn(uint8_t dest, uint8_t note, uint8_t vel) override {
      uint8_t ch, dev;
      if (!useq_resolve(dest, ch, dev, true)) return;
      const uint8_t ins = useq_instrument(dest);
      handleNoteOn(ch, note, vel, ins != MIDI_INST_NONE ? MIDI_DEVICE_INSTRUMENT(ins) : dev);
    }

    void noteOff(uint8_t dest, uint8_t note) override {
      uint8_t ch, dev;
      if (!useq_resolve(dest, ch, dev, true)) return;
      const uint8_t ins = useq_instrument(dest);
      handleNoteOff(ch, note, 0, ins != MIDI_INST_NONE ? MIDI_DEVICE_INSTRUMENT(ins) : dev);
    }

    void pitchedDrum(uint8_t sample, uint8_t note, uint8_t vel) override {
#if NUM_DRUMS > 0
      if (sample > 45) return;                      // note 210 + sample must fit
      set_sample_pitch(sample, powf(2.0f, ((int)note - 72) / 12.0f) * get_sample_p_offset(sample));
      handleNoteOn(drum_midi_channel, 210 + sample, vel, MIDI_DEVICE_INSTRUMENT(MIDI_INST_DRUMS));
#endif
    }

    void controlChange(uint8_t dest, uint8_t cc, uint8_t val) override {
      uint8_t ch, dev;
      if (!useq_resolve(dest, ch, dev, false)) return;
      const uint8_t ins = useq_instrument(dest);
      if (ins != MIDI_INST_NONE) handleControlChangeDevice(ch, cc, val, MIDI_DEVICE_INSTRUMENT(ins));
      else midiControlChange(cc, val, ch, dev);
    }

    void pitchBend(uint8_t dest, int16_t bend) override {
      uint8_t ch, dev;
      if (!useq_resolve(dest, ch, dev, false)) return;
      const uint8_t ins = useq_instrument(dest);
      if (ins != MIDI_INST_NONE) handlePitchBendDevice(ch, bend, MIDI_DEVICE_INSTRUMENT(ins));
      else midiPitchBend(bend, ch, dev);
    }

    void channelPressure(uint8_t dest, uint8_t val) override {
      uint8_t ch, dev;
      if (!useq_resolve(dest, ch, dev, false)) return;
      const uint8_t ins = useq_instrument(dest);
      if (ins != MIDI_INST_NONE) { handleAfterTouchDevice(ch, val, MIDI_DEVICE_INSTRUMENT(ins)); return; }
      switch (dev) {
      case 0: handleAfterTouch(ch, val); break;
      case 3: usbMIDI.sendAfterTouch(val, ch); break;
#ifdef MIDI_DEVICE_USB_HOST
      case 1: for (uint8_t i = 0; i < MAX_USB_MIDI_DEVICES; i++) midi_usb_devices[i]->sendAfterTouch(val, ch); break;
#endif
      default: break;   // DIN: not sent yet
      }
    }

    void polyPressure(uint8_t dest, uint8_t note, uint8_t val) override {
      uint8_t ch, dev;
      if (!useq_resolve(dest, ch, dev, false)) return;
      switch (dev) {
      case 0: handleAfterTouchPoly(ch, note, val); break;
      case 3: usbMIDI.sendAfterTouchPoly(note, val, ch); break;
#ifdef MIDI_DEVICE_USB_HOST
      case 1: for (uint8_t i = 0; i < MAX_USB_MIDI_DEVICES; i++) midi_usb_devices[i]->sendAfterTouchPoly(note, val, ch); break;
#endif
      default: break;
      }
    }

    void midiRealtime(uint8_t type) override {
      switch (type) {
      case USEQ_RT_CLOCK:    midiSendRealtime(midi::Clock); break;
      case USEQ_RT_START:    midiSendRealtime(midi::Start); break;
      case USEQ_RT_STOP:     midiSendRealtime(midi::Stop); break;
      case USEQ_RT_CONTINUE: midiSendRealtime(midi::Continue); break;
      default: break;
      }
    }

    void audioFx(uint8_t dest, uint8_t cmd, uint8_t val) override {
      const uint8_t v = (val > useq_fx_param_max[cmd]) ? useq_fx_param_max[cmd] : val;

      if (dest == USEQ_INS_DRUM) {
        // consumed by the next drum note-on (see handleNoteOn)
        if (cmd != USEQ_FX_CHR) {
          g_drum_fx_override_cmd = cmd;
          g_drum_fx_override_val = v;
        }
        return;
      }

      const int8_t dx = useq_dexed_index(dest);
      if (dx >= 0) {
        const uint8_t i = (uint8_t)dx;
        switch (cmd) {
        case USEQ_FX_REV:
          configuration.fx.reverb_send[i] = v;
          reverb_mixer_r.gain(i, volume_transform(v / 100.0f));
          reverb_mixer_l.gain(i, volume_transform(v / 100.0f));
          break;
        case USEQ_FX_DLY1:
          configuration.fx.delay_level1[i] = v;
          set_dexed_delay_level(0, i, v);
          break;
        case USEQ_FX_DLY2:
          configuration.fx.delay_level2[i] = v;
          set_dexed_delay_level(1, i, v);
          break;
        case USEQ_FX_CHR:
          configuration.fx.chorus_level[i] = v;
          dexed_chorus_mixer_r[i].gain(1, mapfloat(v, 0, 100, 0.0, 0.5));
          dexed_chorus_mixer_l[i].gain(1, mapfloat(v, 0, 100, 0.0, 0.5));
          break;
        case USEQ_FX_PAN:
          configuration.dexed[i].pan = map(v, 0, 127, PANORAMA_MIN, PANORAMA_MAX);
          dexed_mono2stereo[i]->panorama(mapfloat(configuration.dexed[i].pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
          break;
        case USEQ_FX_VOL:
          configuration.dexed[i].sound_intensity = v;
          MicroDexed[i]->setGain(midi_volume_transform(map(v, 0, 100, 0, 127)));
          break;
        default: break;
        }
        return;
      }

      switch (dest) {
      case USEQ_INS_EPIANO:
        switch (cmd) {
        case USEQ_FX_REV:
          configuration.fx.ep_reverb_send = v;
          reverb_mixer_r.gain(REVERB_MIX_CH_EPIANO, volume_transform(v / 100.0f));
          reverb_mixer_l.gain(REVERB_MIX_CH_EPIANO, volume_transform(v / 100.0f));
          break;
        case USEQ_FX_DLY1:
          configuration.fx.ep_delay_send_1 = v;
          global_delay_in_mixer[0]->gain(7, v / 100.0f);
          global_delay_in_mixer[0]->gain(8, v / 100.0f);
          break;
        case USEQ_FX_DLY2:
          configuration.fx.ep_delay_send_2 = v;
          global_delay_in_mixer[1]->gain(7, v / 100.0f);
          global_delay_in_mixer[1]->gain(8, v / 100.0f);
          break;
        case USEQ_FX_CHR:
          configuration.fx.ep_chorus_level = v;
          ep_chorus_mixer_r.gain(1, mapfloat(v, 0, 100, 0.0, 0.5));
          ep_chorus_mixer_l.gain(1, mapfloat(v, 0, 100, 0.0, 0.5));
          break;
        case USEQ_FX_PAN:
          configuration.epiano.pan = map(v, 0, 127, PANORAMA_MIN, PANORAMA_MAX);
          ep_stereo_panorama.panorama(mapfloat(configuration.epiano.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
          break;
        case USEQ_FX_VOL:
          configuration.epiano.sound_intensity = v;
          ep.setVolume(v / 100.0f);
          break;
        default: break;
        }
        break;

      case USEQ_INS_MSYNTH1:
      case USEQ_INS_MSYNTH2: {
        const uint8_t m = dest - USEQ_INS_MSYNTH1;
        switch (cmd) {
        case USEQ_FX_REV:
          microsynth[m].rev_send = v;
          microsynth_mixer_reverb.gain(m, volume_transform(v / 100.0f));
          break;
        case USEQ_FX_DLY1:
          microsynth[m].delay_send[0] = v;
          global_delay_in_mixer[0]->gain(4 + m, v / 100.0f);
          break;
        case USEQ_FX_DLY2:
          microsynth[m].delay_send[1] = v;
          global_delay_in_mixer[1]->gain(4 + m, v / 100.0f);
          break;
        case USEQ_FX_CHR: microsynth[m].chorus_send = v; break;
        case USEQ_FX_PAN: microsynth[m].pan = map(v, 0, 127, PANORAMA_MIN, PANORAMA_MAX); break;
        case USEQ_FX_VOL: microsynth[m].sound_intensity = v; break;
        default: break;
        }
        break;
      }

      case USEQ_INS_BRAIDS:
        switch (cmd) {
        case USEQ_FX_REV:
          braids_osc.rev_send = v;
          braids_mixer_reverb.gain(0, volume_transform(v / 100.0f));
          braids_mixer_reverb.gain(1, volume_transform(v / 100.0f));
          break;
        case USEQ_FX_DLY1:
          braids_osc.delay_send_1 = v;
          global_delay_in_mixer[0]->gain(6, v / 100.0f);
          break;
        case USEQ_FX_DLY2:
          braids_osc.delay_send_2 = v;
          global_delay_in_mixer[1]->gain(6, v / 100.0f);
          break;
        case USEQ_FX_PAN: braids_osc.pan = map(v, 0, 127, PANORAMA_MIN, PANORAMA_MAX); break;
        case USEQ_FX_VOL:
          braids_osc.sound_intensity = v;
          update_braids_volume();
          break;
        default: break;
        }
        break;

      default:
        break;   // other instruments: no per-step audio FX yet
      }
    }

    // main loop: may read from SD card
    USEQ_FLASHMEM void voiceFx(uint8_t dest, uint8_t cmd, uint8_t val) override {
      const int8_t dx = useq_dexed_index(dest);
      if (dx < 0) return;
      const uint8_t i = (uint8_t)dx;

      if (cmd == USEQ_FX_VOICE_CLR) {
        if (useq_ov_active[i]) {
          useq_ov_active[i] = false;
          load_sd_voice(configuration.dexed[i].pool, configuration.dexed[i].bank,
            configuration.dexed[i].voice, i);
        }
        return;
      }
      if (!useq_ov_active[i]) {
        useq_ov_pool[i] = configuration.dexed[i].pool;
        useq_ov_bank[i] = configuration.dexed[i].bank;
        useq_ov_voice[i] = configuration.dexed[i].voice;
        useq_ov_active[i] = true;
      }
      switch (cmd) {
      case USEQ_FX_VOICE_UP:  useq_ov_voice[i] = (useq_ov_voice[i] + 1) % MAX_VOICES; break;
      case USEQ_FX_VOICE_DN:  useq_ov_voice[i] = useq_ov_voice[i] ? useq_ov_voice[i] - 1 : MAX_VOICES - 1; break;
      case USEQ_FX_VOICE_SEL: useq_ov_voice[i] = (val < MAX_VOICES) ? val : MAX_VOICES - 1; break;
      case USEQ_FX_BANK_SEL:  useq_ov_bank[i] = (val < MAX_BANKS) ? val : MAX_BANKS - 1; break;
      case USEQ_FX_POOL_SEL:  useq_ov_pool[i] = (val < DEXED_POOLS) ? val : DEXED_POOLS - 1; break;
      default: return;
      }
      useq_load_voice_keep_config(i, useq_ov_pool[i], useq_ov_bank[i], useq_ov_voice[i]);
    }

    USEQ_FLASHMEM void resetVoiceFx() override {
      for (uint8_t i = 0; i < NUM_DEXED; i++) {
        if (useq_ov_active[i]) {
          useq_ov_active[i] = false;
          load_sd_voice(configuration.dexed[i].pool, configuration.dexed[i].bank,
            configuration.dexed[i].voice, i);
        }
      }
    }
  };

}  // namespace

static UseqFirmwareOutput useq_fw_output;

USEQ_FLASHMEM UseqOutput* useq_firmware_output() {
  return &useq_fw_output;
}
