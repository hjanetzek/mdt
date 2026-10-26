//
// hostaudio.h
//
// The audio "core" of the Linux host build: runs the Teensy Audio graph
// (AudioStream::update_all()) every 128 frames at 44.1 kHz, like
// CTeensyAudioDevice::AudioCoreRun() on the Pi:
//  - SDL2 audio output: rendered in SDL's callback, as many blocks as the
//    device asks for
//  - null output (no audio device, e.g. --headless): rendered in real time
//    on a thread of its own and dropped
// Either way, the rendering thread is "core" 1. Optionally the output is
// recorded to a WAV file (test aid).
//
#ifndef _hostaudio_h
#define _hostaudio_h

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>

class CHostAudio
{
public:
	CHostAudio (void);

	void SetRecordFile (const char *pFileName);

	// SDL2 output, false if there is no audio device
	bool StartSDL (unsigned nBufferFrames);

	void RunNull (void);		// null output, on a thread, does not return

	unsigned GetBlocks (void) const		{ return m_nBlocks; }
	unsigned GetUnderruns (void) const	{ return m_nUnderruns; }

private:
	void RenderBlock (int16_t *pOutput);	// interleaved stereo
	void Record (const int16_t *pFrames, unsigned nFrames);

	static void SDLCallback (void *pParam, Uint8 *pStream, int nLength);

private:
	volatile unsigned m_nBlocks;
	volatile unsigned m_nUnderruns;

	SDL_AudioDeviceID m_Device;
	unsigned m_nBlockFrames;		// valid frames in m_Block
	unsigned m_nBlockPos;			// next frame of m_Block to output
	int16_t m_Block[128 * 2];		// AUDIO_BLOCK_SAMPLES frames

	FILE *m_pRecordFile;
	uint32_t m_nRecordedFrames;
};

#endif
