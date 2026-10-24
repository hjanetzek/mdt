//
// teensyaudiodevice.cpp
//
#include "teensyaudiodevice.h"
#include "output_i2s.h"
#include <circle/util.h>
#include <assert.h>

CTeensyAudioDevice *CTeensyAudioDevice::s_pThis = 0;

CTeensyAudioDevice::CTeensyAudioDevice (CInterruptSystem *pInterrupt, unsigned nSampleRate)
:	CI2SSoundBaseDevice (pInterrupt, nSampleRate, TEENSY_AUDIO_WORDS,
			     TRUE,		// slave: the codec is the clock master
			     0, 0,		// the codec is initialized by the application
			     DeviceModeTXRX),
	m_nOutHead (0),
	m_nOutTail (0),
	m_nInHead (0),
	m_nInTail (0),
	m_nUnderruns (0),
	m_nOverruns (0),
	m_nInputMissing (0),
	m_nBlocks (0)
{
	assert (s_pThis == 0);
	s_pThis = this;
}

CTeensyAudioDevice::~CTeensyAudioDevice (void)
{
	s_pThis = 0;
}

void CTeensyAudioDevice::ResetStatistics (void)
{
	m_nUnderruns = 0;
	m_nOverruns = 0;
	m_nInputMissing = 0;
}

void CTeensyAudioDevice::AudioCoreRun (void)
{
	static const s32 Silence[TEENSY_AUDIO_WORDS] = {0};

	while (1)
	{
		unsigned nOutHead = m_nOutHead;
		if (nOutHead - __atomic_load_n (&m_nOutTail, __ATOMIC_ACQUIRE) >= OutputAhead)
		{
			asm volatile ("yield");

			continue;
		}

		// input of the last DMA period
		const s32 *pInput = Silence;
		unsigned nInTail = m_nInTail;
		if (nInTail != __atomic_load_n (&m_nInHead, __ATOMIC_ACQUIRE))
		{
			pInput = m_InRing[nInTail % RingSize].Frames;
		}
		else
		{
			m_nInputMissing++;
		}

		if (AudioInputI2S::s_pInstance)
		{
			AudioInputI2S::s_pInstance->m_pFrames = pInput;
		}

		AudioStream::update_all ();

		s32 *pOutput = m_OutRing[nOutHead % RingSize].Frames;

		audio_block_t *pLeft = 0;
		audio_block_t *pRight = 0;
		if (AudioOutputI2S::s_pInstance)
		{
			// the graph is not running here, no lock needed for the
			// output object, but release() needs it
			AudioOutputI2S::s_pInstance->takeBlocks (&pLeft, &pRight);
		}

		for (unsigned i = 0; i < TEENSY_AUDIO_FRAMES; i++)
		{
			pOutput[2*i]   = pLeft  ? (s32) pLeft->data[i]  << 8 : 0;
			pOutput[2*i+1] = pRight ? (s32) pRight->data[i] << 8 : 0;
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

		BlockRendered (pOutput, pInput);

		if (pInput != Silence)
		{
			__atomic_store_n (&m_nInTail, nInTail + 1, __ATOMIC_RELEASE);
		}

		__atomic_store_n (&m_nOutHead, nOutHead + 1, __ATOMIC_RELEASE);
		m_nBlocks++;
	}
}

// DMA IRQ (core 0)
unsigned CTeensyAudioDevice::GetChunk (u32 *pBuffer, unsigned nChunkSize)
{
	assert (nChunkSize == TEENSY_AUDIO_WORDS);

	unsigned nOutTail = m_nOutTail;
	if (nOutTail == __atomic_load_n (&m_nOutHead, __ATOMIC_ACQUIRE))
	{
		m_nUnderruns++;
		memset (pBuffer, 0, nChunkSize * sizeof (u32));

		return nChunkSize;
	}

	memcpy (pBuffer, m_OutRing[nOutTail % RingSize].Frames, nChunkSize * sizeof (u32));

	__atomic_store_n (&m_nOutTail, nOutTail + 1, __ATOMIC_RELEASE);

	return nChunkSize;
}

// DMA IRQ (core 0)
void CTeensyAudioDevice::PutChunk (const u32 *pBuffer, unsigned nChunkSize)
{
	assert (nChunkSize == TEENSY_AUDIO_WORDS);

	unsigned nInHead = m_nInHead;
	if (nInHead - __atomic_load_n (&m_nInTail, __ATOMIC_ACQUIRE) >= RingSize)
	{
		m_nOverruns++;

		return;
	}

	memcpy (m_InRing[nInHead % RingSize].Frames, pBuffer, nChunkSize * sizeof (u32));

	__atomic_store_n (&m_nInHead, nInHead + 1, __ATOMIC_RELEASE);
}

CTeensyAudioDevice *CTeensyAudioDevice::Get (void)
{
	return s_pThis;
}
