//
// mdtjam.h
//
// USB host transport for a Native Instruments Maschine Jam (17cc:1500, HID
// only): its HID interface as raw reports for MicroDexed-touch's Jam support
// (maschine_jam.cpp, build flag MASCHINE_JAM), which decodes the controls
// and drives the LEDs. Input reports arrive in the USB IRQ and are queued;
// Process() hands them over from the sketch's loop context (core 0), where
// MDT's output reports are sent too (synchronous, task level).
// Control port: "jam ..." (maschine_jam_command()).
//
#ifndef _mdtjam_h
#define _mdtjam_h

#include <circle/usb/usbhiddevice.h>
#include <circle/usb/usbfunction.h>
#include <circle/string.h>
#include <circle/types.h>

class CMDTJamHID : public CUSBHIDDevice
{
public:
	static const unsigned MaxReportSize = 64;

	CMDTJamHID (CUSBFunction *pFunction);
	~CMDTJamHID (void);

	boolean Configure (void);

	// next input report (report ID first), 0 if none
	unsigned GetReport (u8 *pBuffer);

	// an output report (report ID first), synchronous: interrupt OUT
	// endpoint if there is one, otherwise SET_REPORT on endpoint 0; after
	// MaxSendErrors failures in a row none until the next attach
	boolean SendReport (const u8 *pReport, unsigned nLength);

	static CMDTJamHID *Get (void)		{ return s_pThis; }	// 0 if none

	static CUSBFunction *Factory (CUSBFunction *pParent, CString *pName);

private:
	void ReportHandler (const u8 *pReport, unsigned nReportSize) override;

private:
	static const unsigned QueueSize = 32;	// power of 2
	u8 m_Queue[QueueSize][MaxReportSize];
	unsigned m_nLength[QueueSize];
	volatile unsigned m_nIn;
	volatile unsigned m_nOut;

	boolean m_bUseEndpointOut;
	static const unsigned MaxSendErrors = 8;
	unsigned m_nSendErrors;

	static CMDTJamHID *volatile s_pThis;
};

class CMDTJam
{
public:
	void Initialize (void);		// before the USB host controller

	void Process (void);		// in the sketch's loop context (core 0)

	// control port command "jam ...", FALSE if not ours
	boolean Command (const char *pCommand, CString *pReply);

private:
	static bool SendHandler (const u8 *pReport, unsigned nLength);

	CMDTJamHID *m_pAttached = 0;
};

#endif
