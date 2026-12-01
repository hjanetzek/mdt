//
// audiotestdevice.cpp
//
#include "audiotestdevice.h"
#include "netdebug.h"
#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/sched/scheduler.h>
#include <circle/util.h>
#include <Audio.h>
#include <stdio.h>

static const u16 DataPort = 5001;	// capture data goes to the dev host

CAudioTestDevice::CAudioTestDevice (CInterruptSystem *pInterrupt, CNetSubSystem *pNet)
:	CTeensyAudioDevice (pInterrupt),
	m_pNet (pNet),
	m_pSocket (0),
	m_pData (new s32[4 * MaxFrames]),	// on the heap, CKernel lives on the stack
	m_nFrames (0),
	m_nCaptured (0),
	m_bArmed (FALSE),
	m_nPulse (0),
	m_bPulseOnce (FALSE),
	m_nOnsetRef (0),
	m_bOutOnset (FALSE),
	m_nOutLatency (-1),
	m_nInLatency (-1)
{
}

void CAudioTestDevice::SetOnsetReference (u64 nTicks)
{
	m_nOutLatency = -1;
	m_nInLatency = -1;
	m_bOutOnset = FALSE;
	__atomic_store_n (&m_nOnsetRef, nTicks, __ATOMIC_RELEASE);
}

boolean CAudioTestDevice::HandleCommand (const char *pCommand, CString *pReply)
{
	char Cmd[32];
	float fArg = 0.0f;
	int nArgs = sscanf (pCommand, "%31s %f", Cmd, &fArg);
	if (nArgs < 1)
	{
		return FALSE;
	}

	if (strcmp (Cmd, "stats") == 0)
	{
		pReply->Format ("blocks=%u underruns=%u overruns=%u cpu=%.2f cpumax=%.2f rendermax=%u mem=%u memmax=%u",
				GetBlocks (), GetUnderruns (), GetOverruns (),
				AudioProcessorUsage (), AudioProcessorUsageMax (),
				(unsigned) (GetMaxRenderTicks () * 1000000ULL / audio_cycle_counter_hz ()),
				(unsigned) AudioMemoryUsage (), (unsigned) AudioMemoryUsageMax ());
	}
	else if (strcmp (Cmd, "reset") == 0)
	{
		ResetStatistics ();
		AudioProcessorUsageMaxReset ();
		AudioMemoryUsageMaxReset ();
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "capture") == 0 && nArgs >= 2)
	{
		unsigned nFrames = (unsigned) fArg;
		if (nFrames > MaxFrames)
		{
			nFrames = MaxFrames;
		}

		m_nFrames = nFrames;
		m_nCaptured = 0;
		__atomic_store_n (&m_bArmed, TRUE, __ATOMIC_RELEASE);

		while (__atomic_load_n (&m_bArmed, __ATOMIC_ACQUIRE))
		{
			CScheduler::Get ()->MsSleep (10);
			CNetDebug::Get ()->Alive ();
		}

		SendCapture ();
		pReply->Format ("ok %u", m_nCaptured);
	}
	else if (strcmp (Cmd, "latency") == 0)		// us, -1: not measured
	{
		unsigned nHz = audio_cycle_counter_hz ();
		pReply->Format ("render=%d adc=%d",
				m_nOutLatency < 0 ? -1 : (int) (m_nOutLatency * 1000000 / nHz),
				m_nInLatency < 0 ? -1 : (int) (m_nInLatency * 1000000 / nHz));
	}
	else if (strcmp (Cmd, "pulse1") == 0 && nArgs >= 2)	// one block during the next capture
	{
		m_bPulseOnce = TRUE;
		m_nPulse = (s32) (fArg * 8388607.0f);
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "pulse") == 0 && nArgs >= 2)
	{
		m_bPulseOnce = FALSE;
		m_nPulse = (s32) (fArg * 8388607.0f);
		*pReply = "ok";
	}
	else
	{
		return FALSE;
	}

	return TRUE;
}

// audio core
void CAudioTestDevice::BlockRendered (const s32 *pOutput, const s32 *pInput)
{
	if (m_nPulse != 0 && (!m_bPulseOnce || (m_bArmed && m_nCaptured >= 4 * TEENSY_AUDIO_FRAMES)))
	{
		s32 *pOut = const_cast<s32 *> (pOutput);	// test only: written to the DMA buffer after this
		pOut[0] = pOut[1] = m_nPulse;
		if (m_bPulseOnce)
		{
			m_nPulse = 0;
		}
	}

	u64 nRef = __atomic_load_n (&m_nOnsetRef, __ATOMIC_ACQUIRE);
	if (nRef != 0)
	{
		static const s32 Threshold = 1 << 18;	// -30 dBFS
		u64 nTicksPerSample = audio_cycle_counter_hz () / (unsigned) AUDIO_SAMPLE_RATE_EXACT;
		u64 nBlockStart = GetBlockStartTicks ();

		// rendered output: the time the block was rendered
		if (!m_bOutOnset)
		{
			for (unsigned i = 0; i < TEENSY_AUDIO_FRAMES; i++)
			{
				if (pOutput[2*i] > Threshold || pOutput[2*i] < -Threshold)
				{
					m_nOutLatency = (s64) (nBlockStart - nRef);
					m_bOutOnset = TRUE;
					break;
				}
			}
		}

		// loopback input: sample i was received (FRAMES - i) samples
		// before the block switch
		for (unsigned i = 0; i < TEENSY_AUDIO_FRAMES; i++)
		{
			if (pInput[2*i] > Threshold || pInput[2*i] < -Threshold)
			{
				u64 nSample = nBlockStart - (TEENSY_AUDIO_FRAMES - i) * nTicksPerSample;
				m_nInLatency = (s64) (nSample - nRef);
				__atomic_store_n (&m_nOnsetRef, 0, __ATOMIC_RELEASE);
				break;
			}
		}
	}

	if (!__atomic_load_n (&m_bArmed, __ATOMIC_ACQUIRE))
	{
		return;
	}

	unsigned n = m_nCaptured;
	for (unsigned i = 0; i < TEENSY_AUDIO_FRAMES && n < m_nFrames; i++, n++)
	{
		m_pData[4*n]   = pOutput[2*i];
		m_pData[4*n+1] = pOutput[2*i+1];
		m_pData[4*n+2] = pInput[2*i];
		m_pData[4*n+3] = pInput[2*i+1];
	}
	m_nCaptured = n;

	if (n >= m_nFrames)
	{
		__atomic_store_n (&m_bArmed, FALSE, __ATOMIC_RELEASE);
	}
}

void CAudioTestDevice::SendCapture (void)
{
	if (m_pSocket == 0)
	{
		m_pSocket = new CSocket (m_pNet, IPPROTO_UDP);
	}

	CIPAddress Host (CNetDebug::Get ()->GetRequester ());	// who asked

	const unsigned FramesPerPacket = 88;	// 88 * 16 bytes + header < 1472
	unsigned nFrames = m_nCaptured;

	u8 Packet[8 + FramesPerPacket * 16];
	unsigned nSeq = 0;
	for (unsigned nFrame = 0; nFrame < nFrames; nFrame += FramesPerPacket, nSeq++)
	{
		unsigned nCount = nFrames - nFrame;
		if (nCount > FramesPerPacket)
		{
			nCount = FramesPerPacket;
		}

		u32 Header[2] = {nFrame, nFrames};
		memcpy (Packet, Header, sizeof Header);
		memcpy (Packet + 8, m_pData + 4*nFrame, nCount * 16);

		m_pSocket->SendTo (Packet, 8 + nCount * 16, 0, Host, DataPort);

		if (nSeq % 8 == 7)
		{
			CScheduler::Get ()->MsSleep (1);	// don't flood the 100 Mbit link
		}
	}
}
