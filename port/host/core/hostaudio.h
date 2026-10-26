//
// hostaudio.h
//
// The audio "core" of the host builds: runs the Teensy Audio graph
// (AudioStream::update_all()) every 128 frames at 44.1 kHz, like
// CTeensyAudioDevice::AudioCoreRun() on the Pi:
//  - the platform's audio output (e.g. linux/sdlaudio.h) calls Render() from
//    its callback, for as many frames as the device asks for
//  - null output (no audio device, e.g. --headless): rendered in real time
//    on a thread of its own and dropped
// Either way, the rendering thread is "core" 1. Optionally the output is
// recorded to a WAV file (test aid).
//
#ifndef _hostaudio_h
#define _hostaudio_h

#include <stdint.h>
#include <stdio.h>

class CHostAudio
{
public:
	CHostAudio (void);

	void SetRecordFile (const char *pFileName);

	// nFrames of interleaved stereo, 16 bit, from the output's callback
	void Render (int16_t *pOutput, unsigned nFrames);

	void RunNull (void);		// null output, on a thread, does not return

	unsigned GetBlocks (void) const		{ return m_nBlocks; }
	unsigned GetUnderruns (void) const	{ return m_nUnderruns; }

private:
	void RenderBlock (int16_t *pOutput);	// interleaved stereo
	void Record (const int16_t *pFrames, unsigned nFrames);

private:
	volatile unsigned m_nBlocks;
	volatile unsigned m_nUnderruns;

	unsigned m_nBlockFrames;		// valid frames in m_Block
	unsigned m_nBlockPos;			// next frame of m_Block to output
	int16_t m_Block[128 * 2];		// AUDIO_BLOCK_SAMPLES frames

	FILE *m_pRecordFile;
	uint32_t m_nRecordedFrames;
};

#endif
