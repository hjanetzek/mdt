//
// crashlog.h
//
// Keeps the log of a crashed or hung kernel across the reboot, so it can be
// sent to the dev host by the next boot (the Zynthian has no screen or
// serial console for Circle).
//
// The log is stored in the unused space between the kernel image and
// MEM_KERNEL_END, which neither the firmware nor the next kernel touches.
//
#ifndef _devkit_crashlog_h
#define _devkit_crashlog_h

#include <circle/types.h>

class CCrashLog
{
public:
	// register the panic handler; call early (after CLogger is constructed)
	static void Install (void);

	// copy the current log to the persistent area and reboot immediately
	static void SaveAndReboot (const char *pReason) NORETURN;

	// write the log of the previous boot (if any) to the logger, then clear
	// it; TRUE if there was one (the previous boot crashed or hung)
	static boolean ReportPrevious (void);

	// hang detection: the main loop calls Heartbeat(), a spare core runs
	// MonitorRun(), which saves the log and reboots if the heartbeat stops
	static void Heartbeat (void);
	// pPoll is called about every 10 ms on the monitor core (e.g. display refresh)
	static void MonitorRun (unsigned nTimeoutMs = 4000,
				void (*pPoll) (void *pParam) = 0, void *pParam = 0) NORETURN;

private:
	static void PanicHandler (void);
};

#endif
