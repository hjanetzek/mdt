//
// output_null.h
//
// Teensy outputs without hardware here (USB audio, S/PDIF): they consume
// their input blocks and discard them, so that graphs using them run.
//
#ifndef _output_null_h
#define _output_null_h

#include "AudioStream.h"

class AudioOutputNull : public AudioStream
{
public:
	AudioOutputNull (void) : AudioStream (2, inputQueueArray) {}

	void begin (void) {}

	void update (void) override
	{
		for (int i = 0; i < 2; i++)
		{
			audio_block_t *block = receiveReadOnly (i);
			if (block)
			{
				release (block);
			}
		}
	}

private:
	audio_block_t *inputQueueArray[2];
};

class AudioOutputUSB : public AudioOutputNull {};
class AudioOutputSPDIF3 : public AudioOutputNull {};

#endif
