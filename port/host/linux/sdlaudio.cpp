//
// sdlaudio.cpp
//
#include "sdlaudio.h"
#include <circle/logger.h>
#include <SDL.h>

LOGMODULE ("audio");

static CHostAudio *s_pAudio;
static unsigned s_nRate;

// at the device's rate: our resampling (CHostAudio) is much cheaper than SDL's
static void Callback (void *pParam, Uint8 *pStream, int nLength)
{
	float *pFrames = reinterpret_cast<float *> (pStream);
	s_pAudio->RenderResampled (pFrames, pFrames + 1, 2, nLength / (2 * sizeof (float)), s_nRate);
}

bool sdl_audio_start (CHostAudio *pAudio, unsigned nBufferFrames)
{
	if (SDL_InitSubSystem (SDL_INIT_AUDIO) != 0)
	{
		LOGWARN ("SDL audio: %s", SDL_GetError ());

		return false;
	}

	SDL_AudioSpec Wanted = {}, Obtained;
	Wanted.freq = CHostAudio::SampleRate;
	Wanted.format = AUDIO_F32SYS;
	Wanted.channels = 2;
	Wanted.samples = nBufferFrames;
	Wanted.callback = Callback;
	Wanted.userdata = pAudio;

	// SDL converts the format and channels if the device differs, the rate is ours
	s_pAudio = pAudio;
	SDL_AudioDeviceID Device = SDL_OpenAudioDevice (nullptr, 0, &Wanted, &Obtained,
							SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
	if (!Device)
	{
		LOGWARN ("SDL audio: %s", SDL_GetError ());

		return false;
	}
	s_nRate = Obtained.freq;

	LOGNOTE ("SDL audio: %s, %u Hz, %u frames per buffer", SDL_GetCurrentAudioDriver (),
		 s_nRate, Obtained.samples);

	SDL_PauseAudioDevice (Device, 0);

	return true;
}
