//
// netdebug.h
//
// Remote development support for the Zynthian/Circle port:
//  - forwards the Circle log to a syslog listener on the dev host, given in
//    cmdline.txt as loghost=A.B.C.D (none: no syslog)
//  - UDP control port for test automation (built-in: ping, reboot, uptime);
//    data an application sends back for a command (screenshots, captures)
//    goes to its requester (GetRequester())
//  - hardware watchdog, petted by the control task, so hangs reboot into
//    the newest netboot image
//
#ifndef _devkit_netdebug_h
#define _devkit_netdebug_h

#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/net/ipaddress.h>
#include <circle/sched/task.h>
#include <circle/bcmwatchdog.h>
#include <circle/string.h>
#include <circle/types.h>

#define DEVKIT_SYSLOG_PORT	5514
#define DEVKIT_CONTROL_PORT	5000

class CNetDebug;

// Handler for application specific commands. Return TRUE if the command was
// handled; write the reply (may be empty) into *pReply.
typedef boolean TNetDebugCommandHandler (const char *pCommand, CString *pReply, void *pParam);

// called before a requested reboot (control task, core 0)
typedef void TNetDebugShutdownHandler (void *pParam);

class CNetDebug : public CTask
{
public:
	CNetDebug (CNetSubSystem *pNet, boolean bWatchdog = TRUE);
	~CNetDebug (void);

	// call first in CKernel::Initialize(), so a hang during init reboots too
	void StartWatchdog (void);

	// call after the network is up (CNetSubSystem::IsRunning())
	boolean Initialize (void);

	// the previous boot crashed or hung (its log was reported by Initialize())
	boolean PreviousBootCrashed (void) const	{ return m_bPreviousCrashed; }

	void RegisterCommandHandler (TNetDebugCommandHandler *pHandler, void *pParam);
	void RegisterShutdownHandler (TNetDebugShutdownHandler *pHandler, void *pParam);

	// reset the watchdog timeout; called by the control task itself, but the
	// application main loop should call it too, so a hung main loop reboots
	void Alive (void);

	void Run (void);

	static CNetDebug *Get (void);

	// the sender of the control command being handled (or handled last)
	const CIPAddress &GetRequester (void) const	{ return m_Requester; }

private:
	void WaitForNet (void);
	void HandleCommand (const char *pCommand, CString *pReply);

private:
	CNetSubSystem *m_pNet;
	boolean m_bWatchdog;
	boolean m_bPreviousCrashed;
	CBcmWatchdog m_Watchdog;
	CSocket *m_pSocket;
	CIPAddress m_Requester;

	TNetDebugCommandHandler *m_pHandler;
	void *m_pHandlerParam;
	TNetDebugShutdownHandler *m_pShutdownHandler;
	void *m_pShutdownParam;

	static CNetDebug *s_pThis;
};

#endif
