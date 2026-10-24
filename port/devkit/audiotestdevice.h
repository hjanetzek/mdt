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
	static const unsigned MaxFrames = 4 * 44100;

	CAudioTestDevice (CInterruptSystem *pInterrupt, CNetSubSystem *pNet);

	// TRUE if the command was one of the above
	boolean HandleCommand (const char *pCommand, CString *pReply);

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
};

#endif
