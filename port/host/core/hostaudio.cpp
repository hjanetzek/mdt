//
// hostaudio.cpp
//
#include "hostaudio.h"
#include "Audio.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <time.h>

LOGMODULE ("audio");

static const unsigned SampleRate = 44100;

static_assert (AUDIO_BLOCK_SAMPLES == 128, "m_Block holds 128 frames");

CHostAudio::CHostAudio (void)
:	m_nBlocks (0),
	m_nUnderruns (0),
	m_nBlockFrames (0),
	m_nBlockPos (0),
	m_pRecordFile (nullptr),
	m_nRecordedFrames (0)
{
}

static void PutWAVHeader (FILE *pFile, uint32_t nFrames)
{
	uint32_t nDataBytes = nFrames * 4;
	uint8_t Header[44];
	auto Put32 = [&] (unsigned nOffset, uint32_t nValue)
		{ for (unsigned i = 0; i < 4; i++) Header[nOffset + i] = nValue >> (8 * i); };
	auto Put16 = [&] (unsigned nOffset, uint16_t nValue)
		{ Header[nOffset] = nValue; Header[nOffset + 1] = nValue >> 8; };

	memcpy (Header, "RIFF", 4);	Put32 (4, 36 + nDataBytes);
	memcpy (Header + 8, "WAVEfmt ", 8);
	Put32 (16, 16);			Put16 (20, 1);		// PCM
	Put16 (22, 2);			Put32 (24, SampleRate);
	Put32 (28, SampleRate * 4);	Put16 (32, 4);		Put16 (34, 16);
	memcpy (Header + 36, "data", 4);	Put32 (40, nDataBytes);

	fseek (pFile, 0, SEEK_SET);
	fwrite (Header, 1, sizeof Header, pFile);
	fseek (pFile, 0, SEEK_END);
}

void CHostAudio::SetRecordFile (const char *pFileName)
{
	m_pRecordFile = fopen (pFileName, "wb");
	if (!m_pRecordFile)
	{
		LOGERR ("Cannot write %s", pFileName);

		return;
	}

	PutWAVHeader (m_pRecordFile, 0);
}

void CHostAudio::Record (const int16_t *pFrames, unsigned nFrames)
{
	if (!m_pRecordFile)
	{
		return;
	}

	fwrite (pFrames, 4, nFrames, m_pRecordFile);
	m_nRecordedFrames += nFrames;

	if (m_nRecordedFrames % (SampleRate / 2) < nFrames)
	{
		PutWAVHeader (m_pRecordFile, m_nRecordedFrames);	// valid every 0.5 s
		fflush (m_pRecordFile);
	}
}

void CHostAudio::Render (int16_t *pOutput, unsigned nFrames)
{
	CMultiCoreSupport::SetThisCore (1);	// the output's audio thread renders

	int16_t *pStart = pOutput;
	unsigned nTotal = nFrames;

	while (nFrames > 0)
	{
		if (m_nBlockPos == m_nBlockFrames)
		{
			RenderBlock (m_Block);
			m_nBlockFrames = AUDIO_BLOCK_SAMPLES;
			m_nBlockPos = 0;
			m_nBlocks++;
		}

		unsigned nCopy = m_nBlockFrames - m_nBlockPos;
		if (nCopy > nFrames)
		{
			nCopy = nFrames;
		}

		memcpy (pOutput, m_Block + 2 * m_nBlockPos, nCopy * 4);
		pOutput += 2 * nCopy;
		m_nBlockPos += nCopy;
		nFrames -= nCopy;
	}

	Record (pStart, nTotal);
}

void CHostAudio::RunNull (void)
{
	CMultiCoreSupport::SetThisCore (1);

	const long nBlockNs = 1000000000L * AUDIO_BLOCK_SAMPLES / SampleRate;

	timespec Next;
	clock_gettime (CLOCK_MONOTONIC, &Next);

	while (true)
	{
		RenderBlock (m_Block);
		Record (m_Block, AUDIO_BLOCK_SAMPLES);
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
