//
// usbhid.cpp
//
// A Maschine Jam (17cc:1500, USB HID) on Android: MDTActivity (Java) gets
// the permission, opens the device and claims its HID interface, and hands
// over the file descriptor (nativeHidOpened()); this reads the input reports
// (interrupt IN, a thread) and writes the output reports (interrupt OUT, or
// SET_REPORT on endpoint 0 without one) with usbdevfs, and connects the
// device to the HID core (host_hid_raw_*(), core/hosthid.h), which hands it
// to MDT's Jam support (maschine_jam.cpp).
//
#include "hosthid.h"
#include <circle/logger.h>
#include <jni.h>
#include <linux/usbdevice_fs.h>
#include <sys/ioctl.h>
#include <atomic>
#include <thread>
#include <errno.h>
#include <string.h>

LOGMODULE ("hid");

static const unsigned TimeoutMs = 100;

class CUSBHIDDevice
{
public:
	void Open (int hFile, int nInterface, int nEndpointIn, int nEndpointOut, int nMaxIn)
	{
		m_hFile = hFile;
		m_nInterface = nInterface;
		m_nEndpointIn = nEndpointIn;
		m_nEndpointOut = nEndpointOut;
		m_nMaxIn = nMaxIn > 0 && nMaxIn <= MaxReport ? nMaxIn : MaxReport;

		m_bRunning = true;
		m_Reader = std::thread ([this] { Read (); });

		if (!host_hid_raw_attach (Write, this))
		{
			LOGWARN ("A Jam is attached already");
		}
		LOGNOTE ("Maschine Jam (USB, interface %d, endpoints 0x%02x/0x%02x)",
			 nInterface, nEndpointIn, nEndpointOut);
	}

	void Close (void)
	{
		host_hid_raw_detach ();
		m_bRunning = false;
		if (m_Reader.joinable ())
		{
			m_Reader.join ();
		}
		m_hFile = -1;
		LOGNOTE ("Maschine Jam gone");
	}

	bool IsOpen (void) const	{ return m_hFile >= 0; }

private:
	void Read (void)
	{
		uint8_t Report[MaxReport];
		while (m_bRunning)
		{
			usbdevfs_bulktransfer Transfer = {};
			Transfer.ep = m_nEndpointIn;
			Transfer.len = m_nMaxIn;
			Transfer.timeout = TimeoutMs;
			Transfer.data = Report;

			int nLength = ioctl (m_hFile, USBDEVFS_BULK, &Transfer);
			if (nLength > 0)
			{
				host_hid_raw_report (Report, nLength);
			}
			else if (nLength < 0 && errno != ETIMEDOUT && errno != EAGAIN)
			{
				LOGWARN ("Read: %s", strerror (errno));
				break;			// unplugged; Java detaches
			}
		}
	}

	// an output report (report ID first), from the sketch's thread
	static bool Write (const uint8_t *pReport, unsigned nLength, void *pParam)
	{
		CUSBHIDDevice *pThis = static_cast<CUSBHIDDevice *> (pParam);
		if (pThis->m_hFile < 0)
		{
			return false;
		}

		if (pThis->m_nEndpointOut > 0)
		{
			usbdevfs_bulktransfer Transfer = {};
			Transfer.ep = pThis->m_nEndpointOut;
			Transfer.len = nLength;
			Transfer.timeout = TimeoutMs;
			Transfer.data = (void *) pReport;

			return ioctl (pThis->m_hFile, USBDEVFS_BULK, &Transfer) == (int) nLength;
		}

		// HID SET_REPORT (output) on endpoint 0
		usbdevfs_ctrltransfer Control = {};
		Control.bRequestType = 0x21;		// out, class, interface
		Control.bRequest = 0x09;		// SET_REPORT
		Control.wValue = 0x0200 | pReport[0];	// output report, its ID
		Control.wIndex = pThis->m_nInterface;
		Control.wLength = nLength;
		Control.timeout = TimeoutMs;
		Control.data = (void *) pReport;

		return ioctl (pThis->m_hFile, USBDEVFS_CONTROL, &Control) == (int) nLength;
	}

private:
	static const int MaxReport = 64;

	int m_hFile = -1;
	int m_nInterface = 0;
	int m_nEndpointIn = 0;
	int m_nEndpointOut = 0;			// 0: none
	int m_nMaxIn = MaxReport;
	std::atomic<bool> m_bRunning {false};
	std::thread m_Reader;
};

static CUSBHIDDevice s_Jam;

// from MDTActivity (Java, the UI thread); the descriptor stays Java's
extern "C" JNIEXPORT void JNICALL
Java_org_mdtport_microdexedtouch_MDTActivity_nativeHidOpened (JNIEnv *pEnv, jclass Class, jint hFile,
							       jint nInterface, jint nEndpointIn,
							       jint nEndpointOut, jint nMaxIn)
{
	if (s_Jam.IsOpen ())
	{
		s_Jam.Close ();
	}
	s_Jam.Open (hFile, nInterface, nEndpointIn, nEndpointOut, nMaxIn);
}

extern "C" JNIEXPORT void JNICALL
Java_org_mdtport_microdexedtouch_MDTActivity_nativeHidClosed (JNIEnv *pEnv, jclass Class)
{
	if (s_Jam.IsOpen ())
	{
		s_Jam.Close ();
	}
}
