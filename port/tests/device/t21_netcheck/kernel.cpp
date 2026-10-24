//
// kernel.cpp
//
#include "kernel.h"
#include <circle/util.h>

static const char FromKernel[] = "t21";

CKernel::CKernel (void)
:	m_Screen (m_Options.GetWidth (), m_Options.GetHeight ()),
	m_Timer (&m_Interrupt),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_I2CMaster (1),
	m_NetDebug (&m_Net)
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

	// the Zynthian has no HDMI display, the log goes to syslog anyway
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
		bOK = m_Net.Initialize ();	// waits for DHCP
	}

	if (bOK)
	{
		bOK = m_I2CMaster.Initialize ();
	}

	if (bOK)
	{
		bOK = m_NetDebug.Initialize ();
	}

	return bOK;
}

TShutdownMode CKernel::Run (void)
{
	m_Logger.Write (FromKernel, LogNotice, "Compile time: " __DATE__ " " __TIME__);

	m_NetDebug.RegisterCommandHandler (CommandHandler, this);

	CString I2CDevices;
	ScanI2C (&I2CDevices);
	m_Logger.Write (FromKernel, LogNotice, "I2C1 devices:%s", (const char *) I2CDevices);

	for (unsigned nCount = 0; 1; nCount++)
	{
		m_NetDebug.Alive ();

		if (nCount % 10 == 0)
		{
			m_Logger.Write (FromKernel, LogNotice, "alive, uptime %us, %u C",
					m_Timer.GetUptime (), m_CPUThrottle.GetTemperature ());
		}

		m_Scheduler.Sleep (1);
	}

	return ShutdownHalt;
}

void CKernel::ScanI2C (CString *pResult)
{
	*pResult = "";

	for (u8 ucAddress = 0x08; ucAddress < 0x78; ucAddress++)
	{
		u8 ucDummy;
		if (m_I2CMaster.Read (ucAddress, &ucDummy, 1) == 1)
		{
			CString Address;
			Address.Format (" %02x", (unsigned) ucAddress);
			pResult->Append (Address);
		}
	}
}

boolean CKernel::CommandHandler (const char *pCommand, CString *pReply, void *pParam)
{
	CKernel *pThis = static_cast<CKernel *> (pParam);

	if (strcmp (pCommand, "i2cscan") == 0)
	{
		pThis->ScanI2C (pReply);

		return TRUE;
	}

	if (strcmp (pCommand, "temp") == 0)
	{
		pReply->Format ("%u", pThis->m_CPUThrottle.GetTemperature ());

		return TRUE;
	}

	return FALSE;
}
