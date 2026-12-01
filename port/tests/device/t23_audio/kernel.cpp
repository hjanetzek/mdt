//
// kernel.cpp
//
#include "kernel.h"
#include "crashlog.h"
#include <circle/util.h>
#include <Audio.h>
#include <stdio.h>
#include <stdlib.h>

static const char FromKernel[] = "t23";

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

CKernel::CKernel (void)
:	CMultiCoreSupport (CMemorySystem::Get ()),
	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2CMaster (1),
	m_NetDebug (&m_Net),
	m_ZynADAC (&m_I2CMaster),
	m_AudioDevice (&m_Interrupt, &m_Net)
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
		bOK = m_ZynADAC.Initialize ((unsigned) AUDIO_SAMPLE_RATE_EXACT);
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice, "Compile time: " __DATE__ " " __TIME__);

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
					"blocks %u, underruns %u, overruns %u, cpu %.1f%% (max %.1f%%), mem %u, %u C",
					m_AudioDevice.GetBlocks (), m_AudioDevice.GetUnderruns (),
					m_AudioDevice.GetOverruns (),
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

	if (pThis->m_AudioDevice.HandleCommand (pCommand, pReply))
	{
		return TRUE;
	}

	if (strcmp (Cmd, "clock") == 0)
	{
		pReply->Format ("arm=%u temp=%u uptime=%u", pThis->m_CPUThrottle.GetClockRate (),
				pThis->m_CPUThrottle.GetTemperature (), CTimer::Get ()->GetUptime ());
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
