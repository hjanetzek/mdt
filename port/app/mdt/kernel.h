//
// kernel.h
//
// MicroDexed-touch on Circle (Zynthian V4). Core use:
//  0  Circle (network, USB host, MIDI UART), the sketch: setup(), loop()
//  1  audio: I2S DMA and the Teensy Audio graph
//  2  hang monitor (devkit), display refresh, touch
//  3  TeensyTimerTool timers (sequencer), input sampling (encoders, switches)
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
#include <circle/types.h>
#include <SDCard/emmc.h>
#include "audiotestdevice.h"
#include "netdebug.h"
#include "zynadac.h"
#include "zynscreen.h"
#include "mdtdisplay.h"
#include "zynmcp.h"
#include "mdtinput.h"
#include "zyntouch.h"
#include "mdttouch.h"
#include "mdtusbmidi.h"
#include "mdtjam.h"
#include <circle/usb/usbhcidevice.h>
#include <circle/spimaster.h>
#include <circle/net/socket.h>
#include <circle/net/in.h>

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
	static void IdleHandler (void);
	static boolean CommandHandler (const char *pCommand, CString *pReply, void *pParam);
	static void ShutdownHandler (void *pParam);

	void SendScreenshot (void);

	static void DisplayCorePoll (void *pParam);	// display and touch, core 2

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
	CUSBHCIDevice		m_USBHCI;
	CI2CMaster		m_I2CMaster;
	CCPUThrottle		m_CPUThrottle;
	CNetDebug		m_NetDebug;
	CZynADAC		m_ZynADAC;
	CAudioTestDevice	m_AudioDevice;
	CSPIMaster		m_SPI;			// SPI0: display (CE0), touch (CE1)
	CZynScreen		m_ZynScreen;
	CMDTDisplay		m_Display;
	CZynTouch		m_ZynTouch;
	CMDTTouch		m_Touch;
	CMDTUSBMIDI		m_USBMIDI;
	CSocket			*m_pScreenshotSocket;
	CZynMCP23017		m_MCP;
	CMDTInput		m_Input;
	CMDTJam			m_Jam;
	CEMMCDevice		*m_pEMMC;	// only with "sdcard=1" in cmdline.txt

	enum TBootStep {BootKernel, BootSetup, BootLoop, BootSteps};
	unsigned		m_nBootTicks[BootSteps] = {};	// system timer (us)

	static CKernel *s_pThis;
};

#endif
