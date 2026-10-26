//
// hostaudio.h
//
// The audio "core" of the Linux host build: runs the Teensy Audio graph
// (AudioStream::update_all()) every 128 frames at 44.1 kHz, like
// CTeensyAudioDevice::AudioCoreRun() on the Pi. Step 1: no audio output,
// the blocks are rendered in real time and dropped.
//
#ifndef _hostaudio_h
#define _hostaudio_h

#include <stdint.h>

class CHostAudio
{
public:
	void Run (void);		// on the audio thread, does not return

	unsigned GetBlocks (void) const		{ return m_nBlocks; }
	unsigned GetUnderruns (void) const	{ return m_nUnderruns; }

private:
	void RenderBlock (int16_t *pOutput);	// interleaved stereo

private:
	volatile unsigned m_nBlocks = 0;
	volatile unsigned m_nUnderruns = 0;
};

#endif
