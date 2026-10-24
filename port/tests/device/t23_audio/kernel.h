//
// kernel.h
//
#ifndef _kernel_h
#define _kernel_h

#include <circle/actled.h>
#include <circle/koptions.h>
#include <circle/devicenameservice.h>
#include <circle/screen.h>
#include <circle/nulldevice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/i2cmaster.h>
#include <circle/cputhrottle.h>
#include <circle/multicore.h>
#include <circle/memory.h>
#include <circle/sched/scheduler.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/socket.h>
#include <circle/types.h>
#include "teensyaudiodevice.h"
#include "netdebug.h"
#include "zynadac.h"

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
};

// records output and input frames for the host side analysis
class CCaptureAudioDevice : public CTeensyAudioDevice
{
public:
	static const unsigned MaxFrames = 4 * 44100;

	CCaptureAudioDevice (CInterruptSystem *pInterrupt)
	:	CTeensyAudioDevice (pInterrupt), m_nFrames (0), m_nCaptured (0), m_bArmed (FALSE) {}

	void Arm (unsigned nFrames);
	boolean IsDone (void) const	{ return !m_bArmed; }
	unsigned GetFrames (void) const	{ return m_nCaptured; }
	const s32 *GetData (void) const	{ return m_Data; }	// outL outR inL inR per frame

	void SetPulse (s32 nValue)	{ m_nPulse = nValue; }	// on frame 0 of each block, 0: off

private:
	void BlockRendered (const s32 *pOutput, const s32 *pInput) override;

	s32 m_Data[4 * MaxFrames];
	unsigned m_nFrames;
	volatile unsigned m_nCaptured;
	volatile boolean m_bArmed;
	volatile s32 m_nPulse = 0;
};

class CKernel : public CMultiCoreSupport
{
public:
	CKernel (void);
	~CKernel (void);

	boolean Initialize (void);

	TShutdownMode Run (void);

	void Run (unsigned nCore) override;

private:
	static boolean CommandHandler (const char *pCommand, CString *pReply, void *pParam);
	void SendCapture (void);

private:
	// do not change this order
	CActLED			m_ActLED;
	CKernelOptions		m_Options;
	CDeviceNameService	m_DeviceNameService;
	CScreenDevice		m_Screen;
	CNullDevice		m_NullDevice;
	CExceptionHandler	m_ExceptionHandler;
	CInterruptSystem	m_Interrupt;
	CTimer			m_Timer;
	CLogger			m_Logger;
	CScheduler		m_Scheduler;
	CNetSubSystem		m_Net;
	CI2CMaster		m_I2CMaster;
	CCPUThrottle		m_CPUThrottle;
	CNetDebug		m_NetDebug;
	CZynADAC		m_ZynADAC;
	CCaptureAudioDevice	m_AudioDevice;
	CSocket			*m_pDataSocket;
};

#endif
