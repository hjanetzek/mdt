//
// hostaudio.cpp
//
#include "hostaudio.h"
#include "Audio.h"
#include <time.h>

void CHostAudio::Run (void)
{
	const long nBlockNs = 1000000000L * AUDIO_BLOCK_SAMPLES / 44100;

	int16_t Output[AUDIO_BLOCK_SAMPLES * 2];

	timespec Next;
	clock_gettime (CLOCK_MONOTONIC, &Next);

	while (true)
	{
		RenderBlock (Output);
		m_nBlocks++;

		Next.tv_nsec += nBlockNs;
		if (Next.tv_nsec >= 1000000000L)
		{
			Next.tv_nsec -= 1000000000L;
			Next.tv_sec++;
		}

		timespec Now;
		clock_gettime (CLOCK_MONOTONIC, &Now);
		if (   Now.tv_sec > Next.tv_sec
		    || (Now.tv_sec == Next.tv_sec && Now.tv_nsec > Next.tv_nsec))
		{
			m_nUnderruns++;
			Next = Now;		// too slow, no burst
		}

		clock_nanosleep (CLOCK_MONOTONIC, TIMER_ABSTIME, &Next, nullptr);
	}
}

void CHostAudio::RenderBlock (int16_t *pOutput)
{
	AudioStream::update_all ();

	audio_block_t *pLeft = 0;
	audio_block_t *pRight = 0;
	if (AudioOutputI2S::s_pInstance)
	{
		AudioOutputI2S::s_pInstance->takeBlocks (&pLeft, &pRight);
	}

	for (unsigned i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
	{
		pOutput[2*i]   = pLeft  ? pLeft->data[i]  : 0;
		pOutput[2*i+1] = pRight ? pRight->data[i] : 0;
	}

	if (pLeft || pRight)
	{
		audio_lock_set (AUDIO_LOCK_UPDATE);
		if (pLeft)
		{
			AudioStream::release (pLeft);
		}
		if (pRight)
		{
			AudioStream::release (pRight);
		}
		audio_lock_clear (AUDIO_LOCK_UPDATE);
	}
}
