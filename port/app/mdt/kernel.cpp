//
// kernel.cpp
//
#include "kernel.h"
#include "crashlog.h"
#include <Arduino.h>
#include <TeensyTimerTool.h>
#include <circle/util.h>

static const char FromKernel[] = "mdt";

CKernel *CKernel::s_pThis = nullptr;

CKernel::CKernel (void)
:	CMultiCoreSupport (CMemorySystem::Get ()),
	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2CMaster (1),
	m_NetDebug (&m_Net),
	m_ZynADAC (&m_I2CMaster),
	m_AudioDevice (&m_Interrupt, &m_Net),
	m_pEMMC (nullptr)
{
	s_pThis = this;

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
		bOK = m_ZynADAC.Initialize ();
	}

	if (   bOK
	    && m_Options.GetAppOptionDecimal ("sdcard", 0) == 1)
	{
		m_pEMMC = new CEMMCDevice (&m_Interrupt, &m_Timer, &m_ActLED);
		if (!m_pEMMC->Initialize ())
		{
			m_Logger.Write (FromKernel, LogWarning, "SD card not available");
		}
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice, "Compile time: " __DATE__ " " __TIME__);

	m_NetDebug.RegisterCommandHandler (CommandHandler, this);
	arduino_set_idle_handler (IdleHandler);

	m_CPUThrottle.SetSpeed (CPUSpeedMaximum);

	if (!CMultiCoreSupport::Initialize ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start secondary cores");
	}

	// the I2S output runs from the start, as on the Teensy
	if (!m_AudioDevice.Start ())
	{
		m_Logger.Write (FromKernel, LogPanic, "Cannot start I2S");
	}

	m_Logger.Write (FromKernel, LogNotice, "setup()");
	setup ();
	m_Logger.Write (FromKernel, LogNotice, "loop()");

	while (1)
	{
		loop ();
		yield ();
	}

	return ShutdownHalt;
}

void CKernel::Run (unsigned nCore)
{
	switch (nCore)
	{
	case 1:
		m_AudioDevice.AudioCoreRun ();
		break;

	case 2:
		CCrashLog::MonitorRun ();
		break;

	case 3:
		arduino_timer_run ();
		break;
	}
}

void CKernel::IdleHandler (void)
{
	s_pThis->m_NetDebug.Alive ();
}

boolean CKernel::CommandHandler (const char *pCommand, CString *pReply, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	if (pThis->m_AudioDevice.HandleCommand (pCommand, pReply))	// stats, capture, ...
	{
		return TRUE;
	}

	if (strcmp (pCommand, "mdtstats") == 0)
	{
		pReply->Format ("blocks=%u underruns=%u cpu=%.1f cpumax=%.1f mem=%u memmax=%u temp=%u",
				pThis->m_AudioDevice.GetBlocks (), pThis->m_AudioDevice.GetUnderruns (),
				AudioProcessorUsage (), AudioProcessorUsageMax (),
				AudioMemoryUsage (), AudioMemoryUsageMax (),
				pThis->m_CPUThrottle.GetTemperature ());

		return TRUE;
	}

	return FALSE;
}
