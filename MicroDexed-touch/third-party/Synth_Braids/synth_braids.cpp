#include <Arduino.h>
#include "synth_braids.h"
#include <Audio.h>  // AudioEffectEnvelope
#include "utility/dspinst.h"
#include "effect_envelope.h"

#if defined(AUDIO_SILENCE_SKIP)
// silence skipping (the ports' AudioStream.cpp, the Teensy's audio_silence.cpp):
// a silent block without rendering one, and the updates since the last
// non-silent output of an object
void audio_transmit_silence(AudioStream &stream, unsigned char index);
uint16_t audio_silent_updates(const AudioStream &stream);
#endif


void AudioSynthBraids::update(void)
{
	audio_block_t *block;
	uint32_t i, scale;
	int32_t val1, val2;
	const uint8_t sync_buffer[AUDIO_BLOCK_SAMPLES] = { 0 };
	uint8_t buffer_index = 0;

	// not heard (the Teensy Audio convention: no block, which every object
	// downstream takes as silence); the oscillator stays where it is, a note
	// strikes it again
	if (gate && !gate->isActive())
		return;

		block = allocate();
		if (block) {
			osc.Render(sync_buffer, buffer, AUDIO_BLOCK_SAMPLES);
			for (i=0; i < AUDIO_BLOCK_SAMPLES; i++) {
        val1 = buffer[buffer_index];
        if(buffer_index+1 >= AUDIO_BLOCK_SAMPLES){ // was >: read buffer[128] (UB, GCC 15 drops the loop)
          val2 = 0;
        }else{
          val2 = buffer[buffer_index+1];
        }
			
				scale = (buffer_index >>16) & 0x7FFF;
				val2 *= scale;
				val1 *= 0x10000 - scale;
				block->data[i] = multiply_32x32_rshift32(val1+val2, magnitude);
				buffer_index++;
			}
			
			transmit(block, 0);
			release(block);
			return;
		}
}
