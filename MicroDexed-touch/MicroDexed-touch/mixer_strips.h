/*
   MicroDexed-touch: the pool of mixer strips used by the active synth
   instances (port/ENGINES_PLAN.md step 5).

   A strip is what one synth instance occupies on the shared mixers: a pair
   of master inputs (master_mixer_r / _l), a pair of reverb inputs
   (reverb_mixer_r / _l) and its delay inputs (global_delay_in_mixer[0] and
   [1]: one input each, mono, or two, a stereo pair). The mixers keep their
   sizes; the strips are a pool. The built-in engines keep their fixed
   strips (their level and send code writes fixed channels); a plugin slot
   holding a plugin uses a strip of the pool: its own (slots 1 and 2), else
   one whose engine is left out of the setup (engines.h) and isn't used by
   another slot.

   Using a strip: the engine's patch cords into those inputs are
   disconnected (a mixer input takes one connection; the AudioConnection
   objects are kept), the slot's cords connected, the strip's gains set from
   the slot's volume and sends. While the slot uses it, the engine's own
   gain() calls on those inputs are remembered, not applied
   (template_mixer.hpp), and restored when the slot gives it up: the cords
   back, the engine's last gains.

   Strips aren't uniform: a mono delay input gets the slot's mono sum (its
   output 2, (L + R) / 2); a stereo pair its left and right. An engine whose
   reverb goes through its own send submixer (Braids, TRIO / ANALOG): the
   slot takes the reverb mixer inputs that submixer feeds, not the
   submixer (it then feeds nothing).
   Not in the pool: the engines whose cords into the shared mixers are the
   static patchCord[] (E-Piano, MicroSynth, granular, the drums) and the
   ones sharing one strip between several engines (MicroSynth 1 / 2, the
   sample voices of drums, slices and multisamples).

   Only with SYNTH_PLUGINS (the pool serves the plugin slots); without it
   strip_cord() is a plain AudioConnection.
*/
#ifndef MIXER_STRIPS_H_
#define MIXER_STRIPS_H_

#include <Arduino.h>
#include <Audio.h>

// an engine's patch cord (new AudioConnection): with SYNTH_PLUGINS it is
// remembered when its destination is an input of a strip of the pool
#ifdef SYNTH_PLUGINS
AudioConnection* strip_cord(AudioStream& src, uint8_t out, AudioStream& dst, uint8_t in);
#else
inline AudioConnection* strip_cord(AudioStream& src, uint8_t out, AudioStream& dst, uint8_t in)
{
  return new AudioConnection(src, out, dst, in);
}
#endif

#ifdef SYNTH_PLUGINS

enum StripDelay : uint8_t { STRIP_DELAY_NONE, STRIP_DELAY_MONO, STRIP_DELAY_STEREO };

struct mdt_strip {
  uint8_t owner;       // the engine row it belongs to by default (engines.h)
  uint8_t owner2;      // a second row sharing it (the LXR Drums' note voice), ENGINE_NO_ROW: none
  uint8_t master;      // master_mixer_r / _l input
  uint8_t reverb;      // reverb_mixer_r / _l input
  uint8_t delay;       // global_delay_in_mixer[0] / [1] input (stereo: and the next)
  uint8_t delay_kind;  // StripDelay
};

#define STRIP_NONE 0xFF

uint8_t mixer_strip_count(void);
const mdt_strip* mixer_strip_get(uint8_t strip);  // NULL: no such strip
uint8_t mixer_strip_user(uint8_t strip);          // the plugin slot using it, STRIP_NONE: none
uint8_t mixer_strip_of_slot(uint8_t slot);        // STRIP_NONE: none
uint8_t mixer_strip_of_engine(uint8_t row);       // the strip an engine row owns, STRIP_NONE: none
uint8_t mixer_strip_engine_user(uint8_t row);     // the slot using that engine's strip, STRIP_NONE: none
const char* mixer_strip_name(uint8_t strip);      // its owner's short name ("TR1")

// plugins.cpp: the slot's cords (setup), a free strip for it (STRIP_NONE:
// none), using one (the plugin not yet playing), giving it up (silent)
void mixer_strips_setup(void);
uint8_t mixer_strip_find(uint8_t slot);
void mixer_strip_take(uint8_t slot, uint8_t strip);
void mixer_strip_free(uint8_t slot);
// the slot's gains on its strip: volume (master), reverb send, delay sends,
// and its balance pan -1 (left) .. 1 (right), 0 both sides at full gain
void mixer_strip_gains(uint8_t slot, float master, float reverb, float delay1, float delay2, float pan);
// after the setup changed past engine_set_enabled() (engines.json loaded):
// a slot whose strip's engine is in the setup again moves to another strip
// or, with none free, is emptied (plugin_message says so)
void mixer_strips_check(void);

// test aid "engines strips" / "engines strip I"
void mixer_strips_command(const char* args, char* reply, size_t size);

#endif

#endif
