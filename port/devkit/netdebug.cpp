//
// netdebug.cpp
//
#include "netdebug.h"
#include "crashlog.h"
#include <circle/net/syslogdaemon.h>
#include <circle/koptions.h>
#include <circle/machineinfo.h>
#include <circle/memory.h>
#include <circle/devicetreeblob.h>
#include <circle/netdevice.h>
#include <circle/sched/scheduler.h>
#include <circle/timer.h>
#include <stdio.h>
#include <circle/net/in.h>
#include <circle/sched/scheduler.h>
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/startup.h>
#include <circle/util.h>
#include <circle/synchronize.h>
#include <assert.h>

static const char From[] = "netdebug";

static const unsigned WatchdogSeconds = 10;
static const unsigned InitWatchdogSeconds = CBcmWatchdog::MaxTimeoutSeconds;	// DHCP may be slow

CNetDebug *CNetDebug::s_pThis = 0;

CNetDebug::CNetDebug (CNetSubSystem *pNet, boolean bWatchdog)
:	CTask (TASK_STACK_SIZE, TRUE),
	m_pNet (pNet),
	m_bWatchdog (bWatchdog),
	m_bPreviousCrashed (FALSE),
	m_pSocket (0),
	m_pHandler (0),
	m_pHandlerParam (0),
	m_pShutdownHandler (0),
	m_pShutdownParam (0)
{
	assert (s_pThis == 0);
	s_pThis = this;

	CCrashLog::Install ();
}

CNetDebug::~CNetDebug (void)
{
	delete m_pSocket;
	s_pThis = 0;
}

// Wait for the network (CNetSubSystem::Initialize (FALSE)) only after a
// netboot, and only while it can come up: the link within LinkWaitMs, DHCP
// within DHCPWaitMs. After an SD boot the kernel goes on at once; the log is
// sent once DHCP is bound (earlier messages are lost).
static const unsigned LinkWaitMs = 3000;
static const unsigned DHCPWaitMs = 10000;

// the bootloader's boot mode (device tree /chosen/bootloader/boot-mode, as in
// BOOT_ORDER: 1 SD, 2 network, ...), 0 if unknown
static unsigned BootMode (void)
{
	const CDeviceTreeBlob *pDTB = CMachineInfo::Get ()->GetDTB ();
	if (pDTB == 0)
	{
		return 0;
	}
	const TDeviceTreeNode *pNode = pDTB->FindNode ("/chosen/bootloader");
	const TDeviceTreeProperty *pProperty = pNode ? pDTB->FindProperty (pNode, "boot-mode") : 0;
	return pProperty && pDTB->GetPropertyValueLength (pProperty) >= 4
		? pDTB->GetPropertyValueWord (pProperty, 0) : 0;
}

void CNetDebug::WaitForNet (void)
{
	const unsigned nBootMode = BootMode ();
	CLogger::Get ()->Write (From, LogNotice, "Boot mode %u", nBootMode);
	if (nBootMode == 1)
	{
		return;
	}

	const unsigned nStart = CTimer::Get ()->GetClockTicks ();
	while (!m_pNet->IsRunning ())
	{
		const unsigned nMs = (CTimer::Get ()->GetClockTicks () - nStart) / (CLOCKHZ / 1000);
		CNetDevice *pDevice = CNetDevice::GetNetDevice (NetDeviceTypeEthernet);
		const boolean bLinkUp = pDevice != 0 && pDevice->IsLinkUp ();
		if (   (!bLinkUp && nMs >= LinkWaitMs)
		    || nMs >= DHCPWaitMs)
		{
			CLogger::Get ()->Write (From, LogWarning, "No network (%s), going on without",
						bLinkUp ? "no DHCP" : "link down");
			return;
		}

		CScheduler::Get ()->MsSleep (10);
	}
}

boolean CNetDebug::Initialize (void)
{
	WaitForNet ();

	// cmdline.txt: loghost=A.B.C.D
	const char *pLogHost = CKernelOptions::Get ()->GetAppOptionString ("loghost");
	unsigned a, b, c, d;
	if (pLogHost && sscanf (pLogHost, "%u.%u.%u.%u", &a, &b, &c, &d) == 4)
	{
		const u8 HostIP[] = {(u8) a, (u8) b, (u8) c, (u8) d};
		CIPAddress Host (HostIP);
		new CSysLogDaemon (m_pNet, Host, DEVKIT_SYSLOG_PORT);
	}

	m_bPreviousCrashed = CCrashLog::ReportPrevious ();

	m_pSocket = new CSocket (m_pNet, IPPROTO_UDP);
	if (m_pSocket->Bind (DEVKIT_CONTROL_PORT) < 0)
	{
		CLogger::Get ()->Write (From, LogError, "Cannot bind control port");
		return FALSE;
	}

	CString IP;
	m_pNet->GetConfig ()->GetIPAddress ()->Format (&IP);
	CLogger::Get ()->Write (From, LogNotice, "Control port %s:%u, watchdog %s",
				(const char *) IP, DEVKIT_CONTROL_PORT,
				m_bWatchdog ? "on" : "off");

	Alive ();

	Start ();

	return TRUE;
}

void CNetDebug::StartWatchdog (void)
{
	if (m_bWatchdog)
	{
		m_Watchdog.Start (InitWatchdogSeconds);
	}
}

void CNetDebug::RegisterCommandHandler (TNetDebugCommandHandler *pHandler, void *pParam)
{
	m_pHandler = pHandler;
	m_pHandlerParam = pParam;
}

void CNetDebug::RegisterShutdownHandler (TNetDebugShutdownHandler *pHandler, void *pParam)
{
	m_pShutdownParam = pParam;
	m_pShutdownHandler = pHandler;
}

void CNetDebug::Alive (void)
{
	CCrashLog::Heartbeat ();

	if (m_bWatchdog)
	{
		m_Watchdog.Start (WatchdogSeconds);
	}
}

void CNetDebug::Run (void)
{
	char Buffer[FRAME_BUFFER_SIZE+1];

	while (1)
	{
		CIPAddress Sender;
		u16 usSenderPort;
		int nLength = m_pSocket->ReceiveFrom (Buffer, FRAME_BUFFER_SIZE, MSG_DONTWAIT,
						      &Sender, &usSenderPort);
		if (nLength <= 0)
		{
			CScheduler::Get ()->MsSleep (20);

			continue;
		}

		while (nLength > 0 && (Buffer[nLength-1] == '\n' || Buffer[nLength-1] == '\r'))
		{
			nLength--;
		}
		Buffer[nLength] = '\0';

		CString Reply;
		m_Requester.Set (Sender);
		HandleCommand (Buffer, &Reply);

		m_pSocket->SendTo ((const char *) Reply, Reply.GetLength (), 0, Sender, usSenderPort);
	}
}

void CNetDebug::HandleCommand (const char *pCommand, CString *pReply)
{
	if (strcmp (pCommand, "ping") == 0)
	{
		*pReply = "pong";
	}
	else if (strcmp (pCommand, "uptime") == 0)
	{
		pReply->Format ("%lu", (unsigned long) CTimer::Get ()->GetUptime ());
	}
	else if (strcmp (pCommand, "mem") == 0)	// heaps: never allocated space
	{
		CMemorySystem *pMemory = CMemorySystem::Get ();
		pReply->Format ("ram %u MB, heap low free %lu KB, heap high free %lu KB",
				CMachineInfo::Get ()->GetRAMSize (),
				(unsigned long) pMemory->GetHeapFreeSpace (HEAP_LOW) / 1024,
				(unsigned long) pMemory->GetHeapFreeSpace (HEAP_HIGH) / 1024);
	}
	else if (strcmp (pCommand, "bootmode") == 0)
	{
		pReply->Format ("%u", BootMode ());
	}
	else if (strcmp (pCommand, "reboot") == 0)
	{
		CLogger::Get ()->Write (From, LogNotice, "Reboot requested");
		if (m_pShutdownHandler != 0)
		{
			(*m_pShutdownHandler) (m_pShutdownParam);
		}
		CScheduler::Get ()->MsSleep (100);	// let the log message (and what the
							// handler sent) go out

		reboot ();
	}
	else if (strcmp (pCommand, "hang") == 0)	// test the watchdog
	{
		CLogger::Get ()->Write (From, LogNotice, "Hanging with IRQs off");
		CScheduler::Get ()->MsSleep (100);

		DisableIRQs ();
		while (1)
		{
		}
	}
	else if (strcmp (pCommand, "panic") == 0)	// test the crash log
	{
		CLogger::Get ()->Write (From, LogPanic, "Panic requested");
	}
	else if (m_pHandler != 0 && (*m_pHandler) (pCommand, pReply, m_pHandlerParam))
	{
		// handled by the application
	}
	else
	{
		pReply->Format ("error: unknown command \"%s\"", pCommand);
	}
}

CNetDebug *CNetDebug::Get (void)
{
	return s_pThis;
}
