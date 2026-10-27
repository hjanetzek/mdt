//
// crashlog.cpp
//
#include "crashlog.h"
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/bcmwatchdog.h>
#include <circle/memorymap.h>
#include <circle/synchronize.h>
#include <circle/util.h>

static const char From[] = "crashlog";

static const u32 Magic = 0x43524C47;		// "CRLG"
static const unsigned AreaSize = 0x10000;

struct TCrashLog
{
	u32	nMagic;
	u32	nLength;
	char	Reason[64];
	char	Text[AreaSize - 72];
};

extern "C" u8 _end;

static volatile u64 s_nHeartbeat = 0;

static TCrashLog *GetArea (void)
{
	uintptr nArea = MEM_KERNEL_END - AreaSize;
	if ((uintptr) &_end > nArea)
	{
		return 0;	// kernel image too large, no space left
	}

	return (TCrashLog *) nArea;
}

void CCrashLog::Install (void)
{
	CLogger::Get ()->RegisterPanicHandler (PanicHandler);
}

void CCrashLog::SaveAndReboot (const char *pReason)
{
	TCrashLog *pLog = GetArea ();
	if (pLog != 0)
	{
		int nLength = CLogger::Get ()->Read (pLog->Text, sizeof pLog->Text - 1, FALSE);
		pLog->nLength = nLength > 0 ? nLength : 0;
		pLog->Text[pLog->nLength] = '\0';
		strncpy (pLog->Reason, pReason, sizeof pLog->Reason - 1);
		pLog->Reason[sizeof pLog->Reason - 1] = '\0';
		pLog->nMagic = Magic;

		CleanAndInvalidateDataCacheRange ((uintptr) pLog, sizeof *pLog);
	}

	CBcmWatchdog Watchdog;
	Watchdog.Restart ();

	while (1)
	{
		// wait for the reset
	}
}

boolean CCrashLog::ReportPrevious (void)
{
	TCrashLog *pLog = GetArea ();
	if (pLog == 0)
	{
		CLogger::Get ()->Write (From, LogWarning, "No space for the crash log");

		return FALSE;
	}

	InvalidateDataCacheRange ((uintptr) pLog, sizeof *pLog);
	if (pLog->nMagic != Magic || pLog->nLength >= sizeof pLog->Text)
	{
		return FALSE;
	}

	pLog->Reason[sizeof pLog->Reason - 1] = '\0';
	pLog->Text[pLog->nLength] = '\0';

	CLogger::Get ()->Write (From, LogWarning, ">>> previous boot ended with: %s", pLog->Reason);

	// one log message per line, without the color escape sequences
	char *pLine = pLog->Text;
	while (*pLine != '\0')
	{
		char *pEnd = strchr (pLine, '\n');
		if (pEnd != 0)
		{
			*pEnd = '\0';
		}

		char Clean[200];
		unsigned n = 0;
		for (const char *p = pLine; *p != '\0' && n < sizeof Clean - 1; p++)
		{
			if (*p == '\x1b')
			{
				while (*p != '\0' && *p != 'm')
				{
					p++;
				}
				if (*p == '\0')
				{
					break;
				}

				continue;
			}

			Clean[n++] = *p;
		}
		Clean[n] = '\0';

		if (n > 0)
		{
			CLogger::Get ()->Write (From, LogWarning, ">>> %s", Clean);
		}

		if (pEnd == 0)
		{
			break;
		}
		pLine = pEnd + 1;
	}

	CLogger::Get ()->Write (From, LogWarning, ">>> end of previous boot log");

	pLog->nMagic = 0;
	CleanAndInvalidateDataCacheRange ((uintptr) pLog, sizeof *pLog);

	return TRUE;
}

void CCrashLog::Heartbeat (void)
{
	__atomic_add_fetch (&s_nHeartbeat, 1, __ATOMIC_RELAXED);
}

// a delay that sleeps (wfe) instead of spinning; needs the timer event stream
static void SleepMs (unsigned nMs)
{
	const u64 nEnd = CTimer::GetClockTicks64 () + (u64) nMs * (CLOCKHZ / 1000);
	while (CTimer::GetClockTicks64 () < nEnd)
	{
		WaitForEvent ();
	}
}

void CCrashLog::MonitorRun (unsigned nTimeoutMs, void (*pPoll) (void *pParam), void *pParam)
{
	// wait for the first heartbeat, init may take long (DHCP)
	while (__atomic_load_n (&s_nHeartbeat, __ATOMIC_RELAXED) == 0)
	{
		if (pPoll)
		{
			(*pPoll) (pParam);
		}

		SleepMs (10);
	}

	u64 nLast = 0;
	u64 nLastChange = CTimer::GetClockTicks64 ();
	while (1)
	{
		if (pPoll)
		{
			(*pPoll) (pParam);
		}

		SleepMs (10);

		u64 nNow = __atomic_load_n (&s_nHeartbeat, __ATOMIC_RELAXED);
		u64 nTicks = CTimer::GetClockTicks64 ();
		if (nNow != nLast)
		{
			nLast = nNow;
			nLastChange = nTicks;

			continue;
		}

		if (nTicks - nLastChange >= (u64) nTimeoutMs * (CLOCKHZ / 1000))
		{
			SaveAndReboot ("hang (main loop heartbeat stopped)");
		}
	}
}

void CCrashLog::PanicHandler (void)
{
	SaveAndReboot ("panic");
}
