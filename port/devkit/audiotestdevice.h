//
// audiotestdevice.h
//
// CTeensyAudioDevice with test support for the dev host (tools/audiotest.py):
//   capture <frames>   record output and input frames, send them to UDP 5001
//   pulse <fraction>   overwrite frame 0 of each output block (0: off)
//   stats, reset       block, underrun and CPU statistics
//
#ifndef _devkit_audiotestdevice_h
#define _devkit_audiotestdevice_h

#include "teensyaudiodevice.h"
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/string.h>
#include <circle/types.h>

class CAudioTestDevice : public CTeensyAudioDevice
{
public:
	static const unsigned MaxFrames = 4 * 48000;	// 4 s at 48 kHz

	CAudioTestDevice (CInterruptSystem *pInterrupt, CNetSubSystem *pNet);

	// TRUE if the command was one of the above
	boolean HandleCommand (const char *pCommand, CString *pReply);

	// latency probe: the time of an event (e.g. MIDI note-on received),
	// the next onset above the threshold in the output and in the
	// loopback input is measured against it ("latency" command)
	void SetOnsetReference (u64 nTicks);

private:
	void BlockRendered (const s32 *pOutput, const s32 *pInput) override;

	void SendCapture (void);

private:
	CNetSubSystem *m_pNet;
	CSocket *m_pSocket;

	s32 *m_pData;				// outL outR inL inR per frame, MaxFrames
	unsigned m_nFrames;
	volatile unsigned m_nCaptured;
	volatile boolean m_bArmed;
	volatile s32 m_nPulse;
	volatile boolean m_bPulseOnce;		// pulse in one block only (latency)

	volatile u64 m_nOnsetRef;		// 0: not armed
	volatile boolean m_bOutOnset;
	volatile s64 m_nOutLatency;		// ticks, -1: none
	volatile s64 m_nInLatency;
};

#endif
