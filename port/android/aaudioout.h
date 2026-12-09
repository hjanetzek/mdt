//
// aaudioout.h
//
// AAudio output of the Android build: the engine's rate (48 kHz, the native rate
// of most devices: no resampling in AAudio), stereo, 16 bit, low latency;
// CHostAudio renders in AAudio's callback (which becomes "core" 1). Stopped
// while the activity is paused; reopened after the device changed (e.g.
// headphones plugged in).
//
#ifndef _aaudioout_h
#define _aaudioout_h

#include "hostaudio.h"
#include <aaudio/AAudio.h>

class CAAudioOutput
{
public:
	CAAudioOutput (CHostAudio *pAudio) : m_pAudio (pAudio) {}

	bool Start (void);		// false: no audio output
	void Stop (void);

	// from the main loop: reopens the stream after an error
	void Check (void);

private:
	static aaudio_data_callback_result_t DataCallback (AAudioStream *pStream, void *pParam,
							   void *pData, int32_t nFrames);
	static void ErrorCallback (AAudioStream *pStream, void *pParam, aaudio_result_t nError);
	static bool Suspend (bool bSuspend, void *pParam);	// CHostAudio::SetSuspend()

private:
	CHostAudio *m_pAudio;
	AAudioStream *m_pStream = nullptr;	// atomic where Suspend() may run
	volatile bool m_bError = false;
};

#endif
