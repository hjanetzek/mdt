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
#include <circle/serial.h>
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
#include <circle/types.h>
#include "audiotestdevice.h"
#include "netdebug.h"
#include "zynadac.h"
#include "midiparser.h"

enum TShutdownMode
{
	ShutdownNone,
	ShutdownHalt,
	ShutdownReboot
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
	void LoadVoice (unsigned nBank, unsigned nVoice);

	static void MIDIHandler (u8 ucStatus, u8 ucData1, u8 ucData2, void *pParam);
	static boolean CommandHandler (const char *pCommand, CString *pReply, void *pParam);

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
	CSerialDevice		m_MIDISerial;		// DIN MIDI on UART0 (GPIO14/15)
	CCPUThrottle		m_CPUThrottle;
	CNetDebug		m_NetDebug;
	CZynADAC		m_ZynADAC;
	CAudioTestDevice	m_AudioDevice;
	CMIDIParser		m_MIDIParser;

	unsigned m_nMIDIBytes;
	unsigned m_nNotesOn;
	unsigned m_nNotesOff;
	u8 m_LastMessage[3];
	unsigned m_nBank;
	volatile boolean m_bLatencyArmed;
	u64 m_nMIDITicks;			// when the last MIDI bytes were read
};

#endif
