//
// aaudioout.cpp
//
#include "aaudioout.h"
#include <circle/logger.h>

LOGMODULE ("audio");

bool CAAudioOutput::Start (void)
{
	if (m_pStream)
	{
		return true;
	}

	AAudioStreamBuilder *pBuilder;
	if (AAudio_createStreamBuilder (&pBuilder) != AAUDIO_OK)
	{
		return false;
	}

	AAudioStreamBuilder_setDirection (pBuilder, AAUDIO_DIRECTION_OUTPUT);
	AAudioStreamBuilder_setSampleRate (pBuilder, CHostAudio::SampleRate);	// the engine's
	AAudioStreamBuilder_setChannelCount (pBuilder, 2);
	AAudioStreamBuilder_setFormat (pBuilder, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setPerformanceMode (pBuilder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
	AAudioStreamBuilder_setDataCallback (pBuilder, DataCallback, this);
	AAudioStreamBuilder_setErrorCallback (pBuilder, ErrorCallback, this);

	aaudio_result_t nResult = AAudioStreamBuilder_openStream (pBuilder, &m_pStream);
	AAudioStreamBuilder_delete (pBuilder);
	if (nResult != AAUDIO_OK)
	{
		LOGWARN ("AAudio: %s", AAudio_convertResultToText (nResult));
		m_pStream = nullptr;

		return false;
	}

	// two bursts of buffering, as low as the device allows
	AAudioStream_setBufferSizeInFrames (m_pStream, 2 * AAudioStream_getFramesPerBurst (m_pStream));

	nResult = AAudioStream_requestStart (m_pStream);
	if (nResult != AAUDIO_OK)
	{
		LOGWARN ("AAudio start: %s", AAudio_convertResultToText (nResult));
		AAudioStream_close (m_pStream);
		m_pStream = nullptr;

		return false;
	}

	m_bError = false;
	m_pAudio->SetSuspendHandler (Suspend, this);
	LOGNOTE ("AAudio: %d Hz, %d frames per burst, buffer %d frames, %s",
		 AAudioStream_getSampleRate (m_pStream), AAudioStream_getFramesPerBurst (m_pStream),
		 AAudioStream_getBufferSizeInFrames (m_pStream),
		 AAudioStream_getPerformanceMode (m_pStream) == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY
			? "low latency" : "normal");

	return true;
}

void CAAudioOutput::Stop (void)
{
	if (!m_pStream)
	{
		return;
	}

	// first: the idle suspend (Suspend()) leaves it alone
	AAudioStream *pStream = __atomic_exchange_n (&m_pStream, nullptr, __ATOMIC_ACQ_REL);
	AAudioStream_requestStop (pStream);
	AAudioStream_close (pStream);
}

void CAAudioOutput::Check (void)
{
	if (m_bError && m_pStream)
	{
		LOGNOTE ("AAudio: reopening the stream");
		Stop ();
		Start ();
	}
}

aaudio_data_callback_result_t CAAudioOutput::DataCallback (AAudioStream *pStream, void *pParam,
							    void *pData, int32_t nFrames)
{
	static_cast<CAAudioOutput *> (pParam)->m_pAudio->Render (static_cast<int16_t *> (pData), nFrames);

	return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

// e.g. AAUDIO_ERROR_DISCONNECTED; the stream cannot be closed here
void CAAudioOutput::ErrorCallback (AAudioStream *pStream, void *pParam, aaudio_result_t nError)
{
	static_cast<CAAudioOutput *> (pParam)->m_bError = true;
}

// the idle suspend (CHostAudio::SetSuspend()), on the power thread: the
// stream paused (AAudio may put the device to sleep), started again
bool CAAudioOutput::Suspend (bool bSuspend, void *pParam)
{
	CAAudioOutput *pThis = static_cast<CAAudioOutput *> (pParam);
	AAudioStream *pStream = __atomic_load_n (&pThis->m_pStream, __ATOMIC_ACQUIRE);
	if (!pStream)
	{
		return false;
	}

	aaudio_result_t nResult = bSuspend ? AAudioStream_requestPause (pStream) : AAudioStream_requestStart (pStream);
	if (nResult != AAUDIO_OK)
	{
		LOGWARN ("AAudio %s: %s", bSuspend ? "pause" : "start", AAudio_convertResultToText (nResult));

		return false;
	}

	return true;
}
