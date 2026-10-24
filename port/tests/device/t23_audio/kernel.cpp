//
// kernel.cpp
//
#include "kernel.h"
#include "crashlog.h"
#include <circle/net/in.h>
#include <circle/util.h>
#include <Audio.h>
#include <stdio.h>
#include <stdlib.h>

static const char FromKernel[] = "t23";

static const u16 DataPort = 5001;	// capture data goes to the dev host

// bring-up: log a step and let the syslog task send it before going on
#define CHECKPOINT(...)	do { CLogger::Get ()->Write (FromKernel, LogNotice, __VA_ARGS__); \
			     CScheduler::Get ()->MsSleep (200); } while (0)

// the audio graph, constructed before main() as in an Arduino sketch
AudioInputI2S		i2s_in;
AudioSynthWaveformSine	sine_l;
AudioSynthWaveformSine	sine_r;
AudioMixer4		mix_l;
AudioMixer4		mix_r;
AudioOutputI2S		i2s_out;
AudioConnection		c1 (sine_l, 0, mix_l, 0);
AudioConnection		c2 (sine_r, 0, mix_r, 0);
AudioConnection		c3 (i2s_in, 0, mix_l, 1);	// thru, gain 0 by default
AudioConnection		c4 (i2s_in, 1, mix_r, 1);
AudioConnection		c5 (mix_l, 0, i2s_out, 0);
AudioConnection		c6 (mix_r, 0, i2s_out, 1);

void CCaptureAudioDevice::Arm (unsigned nFrames)
{
	if (nFrames > MaxFrames)
	{
		nFrames = MaxFrames;
	}

	m_nFrames = nFrames;
	m_nCaptured = 0;
	__atomic_store_n (&m_bArmed, TRUE, __ATOMIC_RELEASE);
}

// audio core
void CCaptureAudioDevice::BlockRendered (const s32 *pOutput, const s32 *pInput)
{
	if (m_nPulse != 0)
	{
		s32 *pOut = const_cast<s32 *> (pOutput);	// test only: still in our ring
		pOut[0] = pOut[1] = m_nPulse;
	}

	if (!__atomic_load_n (&m_bArmed, __ATOMIC_ACQUIRE))
	{
		return;
	}

	unsigned n = m_nCaptured;
	for (unsigned i = 0; i < TEENSY_AUDIO_FRAMES && n < m_nFrames; i++, n++)
	{
		m_Data[4*n]   = pOutput[2*i];
		m_Data[4*n+1] = pOutput[2*i+1];
		m_Data[4*n+2] = pInput[2*i];
		m_Data[4*n+3] = pInput[2*i+1];
	}
	m_nCaptured = n;

	if (n >= m_nFrames)
	{
		__atomic_store_n (&m_bArmed, FALSE, __ATOMIC_RELEASE);
	}
}

CKernel::CKernel (void)
:	CMultiCoreSupport (CMemorySystem::Get ()),
	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2CMaster (1),
	m_NetDebug (&m_Net),
	m_ZynADAC (&m_I2CMaster),
	m_AudioDevice (&m_Interrupt),
	m_pDataSocket (0)
{
	m_ActLED.Blink (5);	// show we are alive
}

CKernel::~CKernel (void)
{
}

boolean CKernel::Initialize (void)
{
	boolean bOK = TRUE;

	m_NetDebug.StartWatchdog ();

	boolean bScreen = m_Screen.Initialize ();

	if (bOK)
	{
		bOK = m_Logger.Initialize (bScreen ? (CDevice *) &m_Screen : &m_NullDevice);
	}

	if (bOK)
	{
		bOK = m_Interrupt.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Timer.Initialize ();
	}

	if (bOK)
	{
		bOK = m_Net.Initialize ();
	}

	if (bOK)
	{
		bOK = m_I2CMaster.Initialize ();
	}

	if (bOK)
	{
		bOK = m_NetDebug.Initialize ();
	}

	if (bOK)
	{
		CHECKPOINT ("Network up, init codec");
		bOK = m_ZynADAC.Initialize ();
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice, "Compile time: " __DATE__ " " __TIME__);

	m_pDataSocket = new CSocket (&m_Net, IPPROTO_UDP);
	m_NetDebug.RegisterCommandHandler (CommandHandler, this);

	CHECKPOINT ("AudioMemory");
	AudioMemory (32);

	sine_l.frequency (1000.0f);
	sine_l.amplitude (0.5f);
	sine_r.frequency (1500.0f);
	sine_r.amplitude (0.5f);
	mix_l.gain (1, 0.0f);
	mix_r.gain (1, 0.0f);

	// start the audio core first, it pre-renders blocks for the DMA
	CHECKPOINT ("Starting cores");
	if (!CMultiCoreSupport::Initialize ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start secondary cores");
	}

	CHECKPOINT ("Starting I2S, %u blocks rendered", m_AudioDevice.GetBlocks ());
	if (!m_AudioDevice.Start ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start I2S");
	}

	m_Logger.Write (FromKernel, LogNotice, "Audio running");

	for (unsigned nCount = 0; 1; nCount++)
	{
		m_NetDebug.Alive ();

		if (nCount % 10 == 0)
		{
			m_Logger.Write (FromKernel, LogNotice,
					"blocks %u, underruns %u, overruns %u, no input %u, cpu %.1f%% (max %.1f%%), mem %u, %u C",
					m_AudioDevice.GetBlocks (), m_AudioDevice.GetUnderruns (),
					m_AudioDevice.GetOverruns (), m_AudioDevice.GetInputMissing (),
					AudioProcessorUsage (), AudioProcessorUsageMax (),
					(unsigned) AudioMemoryUsageMax (), m_CPUThrottle.GetTemperature ());
		}

		m_Scheduler.Sleep (1);
	}

	return ShutdownHalt;
}

void CKernel::Run (unsigned nCore)
{
	if (nCore == 1)
	{
		m_AudioDevice.AudioCoreRun ();
	}
	else if (nCore == 2)
	{
		CCrashLog::MonitorRun ();
	}
}

void CKernel::SendCapture (void)
{
	static const u8 HostIP[] = {DEVKIT_HOST_IP};
	CIPAddress Host (HostIP);

	const unsigned FramesPerPacket = 88;	// 88 * 16 bytes + header < 1472
	unsigned nFrames = m_AudioDevice.GetFrames ();
	const s32 *pData = m_AudioDevice.GetData ();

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
		memcpy (Packet + 8, pData + 4*nFrame, nCount * 16);

		m_pDataSocket->SendTo (Packet, 8 + nCount * 16, 0, Host, DataPort);

		if (nSeq % 8 == 7)
		{
			m_Scheduler.MsSleep (1);	// don't flood the 100 Mbit link
		}
	}
}

boolean CKernel::CommandHandler (const char *pCommand, CString *pReply, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	char Cmd[32];
	float fArg1 = 0.0f, fArg2 = 0.0f;
	int nArgs = sscanf (pCommand, "%31s %f %f", Cmd, &fArg1, &fArg2);
	if (nArgs < 1)
	{
		return FALSE;
	}

	if (strcmp (Cmd, "stats") == 0)
	{
		pReply->Format ("blocks=%u underruns=%u overruns=%u noinput=%u cpu=%.2f cpumax=%.2f mem=%u memmax=%u",
				pThis->m_AudioDevice.GetBlocks (), pThis->m_AudioDevice.GetUnderruns (),
				pThis->m_AudioDevice.GetOverruns (), pThis->m_AudioDevice.GetInputMissing (),
				AudioProcessorUsage (), AudioProcessorUsageMax (),
				(unsigned) AudioMemoryUsage (), (unsigned) AudioMemoryUsageMax ());
	}
	else if (strcmp (Cmd, "reset") == 0)
	{
		pThis->m_AudioDevice.ResetStatistics ();
		AudioProcessorUsageMaxReset ();
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "capture") == 0 && nArgs >= 2)
	{
		pThis->m_AudioDevice.Arm ((unsigned) fArg1);
		while (!pThis->m_AudioDevice.IsDone ())
		{
			pThis->m_Scheduler.MsSleep (10);
			pThis->m_NetDebug.Alive ();
		}
		pThis->SendCapture ();
		pReply->Format ("ok %u", pThis->m_AudioDevice.GetFrames ());
	}
	else if (strcmp (Cmd, "freq") == 0 && nArgs >= 3)
	{
		AudioNoInterrupts ();
		sine_l.frequency (fArg1);
		sine_r.frequency (fArg2);
		AudioInterrupts ();
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "amp") == 0 && nArgs >= 3)
	{
		AudioNoInterrupts ();
		sine_l.amplitude (fArg1);
		sine_r.amplitude (fArg2);
		AudioInterrupts ();
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "thru") == 0 && nArgs >= 2)	// input -> output gain
	{
		AudioNoInterrupts ();
		mix_l.gain (1, fArg1);
		mix_r.gain (1, fArg1);
		AudioInterrupts ();
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "pulse") == 0 && nArgs >= 2)	// fraction of full scale
	{
		pThis->m_AudioDevice.SetPulse ((s32) (fArg1 * 8388607.0f));
		*pReply = "ok";
	}
	else if (strcmp (Cmd, "dacvol") == 0 && nArgs >= 2)	// dB
	{
		*pReply = pThis->m_ZynADAC.SetDACVolume ((int) (fArg1 * 2)) ? "ok" : "error";
	}
	else if (strcmp (Cmd, "adcgain") == 0 && nArgs >= 2)	// dB
	{
		*pReply = pThis->m_ZynADAC.SetADCGain ((int) (fArg1 * 2)) ? "ok" : "error";
	}
	else
	{
		return FALSE;
	}

	return TRUE;
}
