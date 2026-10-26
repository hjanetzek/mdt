//
// output_i2s.h
//
// Circle replacement for the Teensy AudioOutputI2S/AudioInputI2S objects.
// They only hand blocks to/from CTeensyAudioDevice, which owns the I2S
// hardware and calls AudioStream::update_all() on the audio core.
//
#ifndef output_i2s_h_
#define output_i2s_h_

#include "Arduino.h"
#include "AudioStream.h"

class CTeensyAudioDevice;

class AudioOutputI2S : public AudioStream
{
public:
	AudioOutputI2S (void);

	virtual void update (void);

	void begin (void) {}

private:
	friend class CTeensyAudioDevice;
	friend class CHostAudio;

	// called by CTeensyAudioDevice after update_all(); takes ownership
	void takeBlocks (audio_block_t **ppLeft, audio_block_t **ppRight);

	static AudioOutputI2S *s_pInstance;

	audio_block_t *m_pLeft;
	audio_block_t *m_pRight;
	audio_block_t *inputQueueArray[2];
};

class AudioInputI2S : public AudioStream
{
public:
	AudioInputI2S (void);

	virtual void update (void);

	void begin (void) {}

private:
	friend class CTeensyAudioDevice;
	friend class CHostAudio;

	static AudioInputI2S *s_pInstance;

	// interleaved stereo frames received in the last period, set by
	// CTeensyAudioDevice before update_all(), 24 bit samples
	const int32_t *m_pFrames;
};

#endif
