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

static SDL_AudioSpec s_Wanted;
static SDL_AudioDeviceID s_Device;
static unsigned s_nSamples;

static bool Open (void)
{
	SDL_AudioSpec Obtained;
	s_Device = SDL_OpenAudioDevice (nullptr, 0, &s_Wanted, &Obtained, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
	if (!s_Device)
	{
		LOGWARN ("SDL audio: %s", SDL_GetError ());

		return false;
	}
	s_nRate = Obtained.freq;
	s_nSamples = Obtained.samples;
	SDL_PauseAudioDevice (s_Device, 0);

	return true;
}

// the idle suspend (CHostAudio::SetSuspend()): the device is closed, so the
// sound server may suspend the sink (SDL_PauseAudioDevice() would still feed
// it silence), and opened again
static bool Suspend (bool bSuspend, void *pParam)
{
	if (bSuspend)
	{
		SDL_CloseAudioDevice (s_Device);	// waits for a running callback
		s_Device = 0;

		return true;
	}

	return Open ();
}

bool sdl_audio_start (CHostAudio *pAudio, unsigned nBufferFrames)
{
	if (SDL_InitSubSystem (SDL_INIT_AUDIO) != 0)
	{
		LOGWARN ("SDL audio: %s", SDL_GetError ());

		return false;
	}

	s_Wanted.freq = CHostAudio::SampleRate;
	s_Wanted.format = AUDIO_F32SYS;
	s_Wanted.channels = 2;
	s_Wanted.samples = nBufferFrames;
	s_Wanted.callback = Callback;
	s_Wanted.userdata = pAudio;

	// SDL converts the format and channels if the device differs, the rate is ours
	s_pAudio = pAudio;
	if (!Open ())
	{
		return false;
	}

	LOGNOTE ("SDL audio: %s, %u Hz, %u frames per buffer", SDL_GetCurrentAudioDriver (),
		 s_nRate, s_nSamples);

	pAudio->SetSuspendHandler (Suspend, nullptr);

	return true;
}
