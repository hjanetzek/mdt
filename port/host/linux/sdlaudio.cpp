//
// sdlaudio.cpp
//
#include "sdlaudio.h"
#include <circle/logger.h>
#include <SDL.h>

LOGMODULE ("audio");

static void Callback (void *pParam, Uint8 *pStream, int nLength)
{
	static_cast<CHostAudio *> (pParam)->Render ((int16_t *) pStream, nLength / 4);
}

bool sdl_audio_start (CHostAudio *pAudio, unsigned nBufferFrames)
{
	if (SDL_InitSubSystem (SDL_INIT_AUDIO) != 0)
	{
		LOGWARN ("SDL audio: %s", SDL_GetError ());

		return false;
	}

	SDL_AudioSpec Wanted = {}, Obtained;
	Wanted.freq = 44100;
	Wanted.format = AUDIO_S16SYS;
	Wanted.channels = 2;
	Wanted.samples = nBufferFrames;
	Wanted.callback = Callback;
	Wanted.userdata = pAudio;

	// SDL converts if the device differs
	SDL_AudioDeviceID Device = SDL_OpenAudioDevice (nullptr, 0, &Wanted, &Obtained, 0);
	if (!Device)
	{
		LOGWARN ("SDL audio: %s", SDL_GetError ());

		return false;
	}

	LOGNOTE ("SDL audio: %s, %u frames per buffer", SDL_GetCurrentAudioDriver (), Obtained.samples);

	SDL_PauseAudioDevice (Device, 0);

	return true;
}
