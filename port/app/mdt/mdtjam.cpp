//
// mdtjam.cpp
//
#include "mdtjam.h"
#if __has_include("maschine_jam.h")
#include "maschine_jam.h"
#define MDT_MASCHINE_JAM
#endif
#include <circle/usb/usbdevicefactory.h>
#include <circle/usb/usbhid.h>
#include <circle/usb/usbhostcontroller.h>
#include <circle/usb/usbdevice.h>
#include <circle/synchronize.h>
#include <circle/logger.h>
#include <circle/util.h>

#ifndef MDT_MASCHINE_JAM
// MDT without Maschine Jam support: the Jam is not used
static void maschine_jam_attach (bool (*) (const u8 *, unsigned)) {}
static void maschine_jam_report (const u8 *, unsigned) {}
static void maschine_jam_command (const char *, char *pReply, size_t nSize)
{
	strncpy (pReply, "error: no Maschine Jam support", nSize - 1);
	pReply[nSize - 1] = '\0';
}
#endif

static const char From[] = "jam";

CMDTJamHID *volatile CMDTJamHID::s_pThis = 0;

CMDTJamHID::CMDTJamHID (CUSBFunction *pFunction)
:	CUSBHIDDevice (pFunction, MaxReportSize),
	m_nIn (0),
	m_nOut (0),
	m_bUseEndpointOut (TRUE),
	m_nSendErrors (0)
{
}

CMDTJamHID::~CMDTJamHID (void)
{
	if (s_pThis == this)
	{
		s_pThis = 0;
	}
}

boolean CMDTJamHID::Configure (void)
{
	if (!ConfigureHID (MaxReportSize))
	{
		CLogger::Get ()->Write (From, LogError, "Cannot configure HID device");

		return FALSE;
	}

	// the output reports' way, once: the interrupt OUT endpoint if the
	// interface has one (the Jam), SET_REPORT otherwise. Not changed on a
	// failure: the Jam stalls SET_REPORT, and LED updates as stalled control
	// transfers flood the host controller
	m_bUseEndpointOut = GetNumEndpoints () >= 2;

	if (!StartRequest ())
	{
		CLogger::Get ()->Write (From, LogError, "Cannot start the input reports");

		return FALSE;
	}

	s_pThis = this;

	return TRUE;
}

void CMDTJamHID::ReportHandler (const u8 *pReport, unsigned nReportSize)
{
	if (   pReport == 0
	    || nReportSize == 0)
	{
		return;
	}

	unsigned nIn = m_nIn;
	unsigned nNext = (nIn + 1) & (QueueSize - 1);
	if (nNext == m_nOut)
	{
		return;			// full, the report is lost
	}

	if (nReportSize > MaxReportSize)
	{
		nReportSize = MaxReportSize;
	}
	memcpy (m_Queue[nIn], pReport, nReportSize);
	m_nLength[nIn] = nReportSize;
	DataMemBarrier ();
	m_nIn = nNext;
}

unsigned CMDTJamHID::GetReport (u8 *pBuffer)
{
	unsigned nOut = m_nOut;
	if (nOut == m_nIn)
	{
		return 0;
	}

	DataMemBarrier ();
	unsigned nLength = m_nLength[nOut];
	memcpy (pBuffer, m_Queue[nOut], nLength);
	DataMemBarrier ();
	m_nOut = (nOut + 1) & (QueueSize - 1);

	return nLength;
}

boolean CMDTJamHID::SendReport (const u8 *pReport, unsigned nLength)
{
	// a device that keeps failing (unplugged half way, hung): no more reports
	// until it is attached again (MDT sends all LEDs then)
	if (m_nSendErrors >= MaxSendErrors)
	{
		return FALSE;
	}

	// synchronous: the xHCI driver allows one pending transfer per endpoint
	boolean bOK;
	if (m_bUseEndpointOut)
	{
		bOK = SendToEndpointOut (pReport, nLength);
	}
	else
	{
		bOK = GetHost ()->ControlMessage (GetEndpoint0 (),
						  REQUEST_OUT | REQUEST_CLASS | REQUEST_TO_INTERFACE,
						  SET_REPORT, (REPORT_TYPE_OUTPUT << 8) | pReport[0],
						  GetInterfaceNumber (), (void *) pReport, nLength) >= 0;
	}

	if (bOK)
	{
		m_nSendErrors = 0;
	}
	else if (++m_nSendErrors == MaxSendErrors)
	{
		CLogger::Get ()->Write (From, LogWarning, "Output reports fail, stopped until it is attached again");
	}

	return bOK;
}

CUSBFunction *CMDTJamHID::Factory (CUSBFunction *pParent, CString *pName)
{
	if (pName->Compare ("int3-0-0") != 0)
	{
		return 0;
	}

	CString *pVendor = pParent->GetDevice ()->GetName (DeviceNameVendor);
	boolean bJam = pVendor->Compare ("ven17cc-1500") == 0;
	delete pVendor;

	return bJam ? new CMDTJamHID (pParent) : 0;
}

void CMDTJam::Initialize (void)
{
	CUSBDeviceFactory::RegisterFactory (CMDTJamHID::Factory);
}

void CMDTJam::Process (void)
{
	CMDTJamHID *pJam = CMDTJamHID::Get ();
	if (pJam != m_pAttached)
	{
		m_pAttached = pJam;
		maschine_jam_attach (pJam != 0 ? SendHandler : nullptr);

		CLogger::Get ()->Write (From, LogNotice, "Maschine Jam %s",
					pJam != 0 ? "attached (as APC mini mk2)" : "detached");
	}

	if (pJam == 0)
	{
		return;
	}

	u8 Report[CMDTJamHID::MaxReportSize];
	unsigned nLength;
	while ((nLength = pJam->GetReport (Report)) != 0)
	{
		maschine_jam_report (Report, nLength);
	}
}

bool CMDTJam::SendHandler (const u8 *pReport, unsigned nLength)
{
	CMDTJamHID *pJam = CMDTJamHID::Get ();

	return pJam != 0 && pJam->SendReport (pReport, nLength);
}

boolean CMDTJam::Command (const char *pCommand, CString *pReply)
{
	if (strncmp (pCommand, "jam", 3) != 0)
	{
		return FALSE;
	}

	char Reply[128];
	maschine_jam_command (pCommand + 3, Reply, sizeof Reply);
	*pReply = Reply;

	return TRUE;
}
