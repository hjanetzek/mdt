//
// output_i2s.cpp
//
#include "output_i2s.h"
#include <assert.h>

AudioOutputI2S *AudioOutputI2S::s_pInstance = 0;
AudioInputI2S *AudioInputI2S::s_pInstance = 0;

AudioOutputI2S::AudioOutputI2S (void)
:	AudioStream (2, inputQueueArray),
	m_pLeft (0),
	m_pRight (0)
{
	assert (s_pInstance == 0);
	s_pInstance = this;

	update_setup ();
}

void AudioOutputI2S::update (void)
{
	// blocks the device did not pick up are dropped (should not happen)
	if (m_pLeft)
	{
		release (m_pLeft);
	}
	if (m_pRight)
	{
		release (m_pRight);
	}

	m_pLeft = receiveReadOnly (0);
	m_pRight = receiveReadOnly (1);
}

void AudioOutputI2S::takeBlocks (audio_block_t **ppLeft, audio_block_t **ppRight)
{
	*ppLeft = m_pLeft;
	*ppRight = m_pRight;
	m_pLeft = 0;
	m_pRight = 0;
}

AudioInputI2S::AudioInputI2S (void)
:	AudioStream (0, 0),
	m_pFrames (0)
{
	assert (s_pInstance == 0);
	s_pInstance = this;
}

void AudioInputI2S::update (void)
{
	if (!m_pFrames)
	{
		return;
	}

	audio_block_t *pLeft = allocate ();
	audio_block_t *pRight = allocate ();
	if (pLeft && pRight)
	{
		for (unsigned i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
		{
			pLeft->data[i] = (int16_t) (m_pFrames[2*i] >> 8);
			pRight->data[i] = (int16_t) (m_pFrames[2*i+1] >> 8);
		}

		transmit (pLeft, 0);
		transmit (pRight, 1);
	}

	if (pLeft)
	{
		release (pLeft);
	}
	if (pRight)
	{
		release (pRight);
	}
}
