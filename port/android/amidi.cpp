//
// amidi.cpp
//
// USB MIDI devices of the Android build (hostmididevice.h): MDTActivity
// (Java) opens them with MidiManager and hands them over here
// (nativeMidiDeviceOpened()); AMidi reads and writes them. A device's ports
// are its cables, in order (as a USB MIDI device's), so controller code such
// as MDT's My Kontrol support works as on the Pi. A thread per device polls
// its output ports (the device's, i.e. what it sends).
//
#include "hostmididevice.h"
#include <circle/logger.h>
#include <amidi/AMidi.h>
#include <jni.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <unistd.h>

LOGMODULE ("midi");

class CAMidiDevice : public CHostMIDIDevice
{
public:
	CAMidiDevice (const char *pName) : CHostMIDIDevice (pName) {}

	const char *GetKind (void) const override	{ return "amidi"; }

	bool Open (JNIEnv *pEnv, jobject Device, int nID)
	{
		if (AMidiDevice_fromJava (pEnv, Device, &m_pDevice) != AMEDIA_OK)
		{
			m_pDevice = nullptr;

			return false;
		}
		m_nID = nID;

		int nOutPorts = AMidiDevice_getNumOutputPorts (m_pDevice);
		for (int i = 0; i < nOutPorts && i < MaxCables; i++)
		{
			AMidiOutputPort *pPort = nullptr;
			AMidiOutputPort_open (m_pDevice, i, &pPort);
			m_pOutputPorts[m_nOutputPorts++] = pPort;	// nullptr: not opened
		}

		int nInPorts = AMidiDevice_getNumInputPorts (m_pDevice);
		for (int i = 0; i < nInPorts && i < MaxCables; i++)
		{
			AMidiInputPort *pPort = nullptr;
			AMidiInputPort_open (m_pDevice, i, &pPort);
			m_pInputPorts[m_nInputPorts++] = pPort;
		}

		m_bRunning = true;
		m_Reader = std::thread ([this] { Read (); });

		LOGNOTE ("\"%s\": %d out, %d in", GetName (), m_nOutputPorts, m_nInputPorts);

		return true;
	}

	void Close (void)
	{
		m_bRunning = false;
		if (m_Reader.joinable ())
		{
			m_Reader.join ();
		}

		std::lock_guard<std::mutex> Guard (m_SendLock);
		for (int i = 0; i < m_nOutputPorts; i++)
		{
			if (m_pOutputPorts[i])
			{
				AMidiOutputPort_close (m_pOutputPorts[i]);
			}
		}
		for (int i = 0; i < m_nInputPorts; i++)
		{
			if (m_pInputPorts[i])
			{
				AMidiInputPort_close (m_pInputPorts[i]);
			}
		}
		m_nOutputPorts = m_nInputPorts = 0;

		if (m_pDevice)
		{
			AMidiDevice_release (m_pDevice);
			m_pDevice = nullptr;
		}
	}

	int GetID (void) const		{ return m_nID; }

	boolean SendEventPackets (const u8 *pData, unsigned nLength) override
	{
		std::lock_guard<std::mutex> Guard (m_SendLock);

		m_Decoder.Decode (pData, nLength, [this] (unsigned nCable, const u8 *pMessage, unsigned nBytes)
		{
			if (nCable < (unsigned) m_nInputPorts && m_pInputPorts[nCable])
			{
				host_midi_trace_message ("out", GetName (), nCable, pMessage, nBytes);
				AMidiInputPort_send (m_pInputPorts[nCable], pMessage, nBytes);
			}
		});

		return TRUE;
	}

private:
	void Read (void)
	{
		uint8_t Buffer[1024];
		while (m_bRunning)
		{
			bool bReceived = false;
			for (int i = 0; i < m_nOutputPorts; i++)
			{
				if (!m_pOutputPorts[i])
				{
					continue;
				}

				int32_t nOpcode;
				size_t nBytes;
				int64_t nTimestamp;
				while (AMidiOutputPort_receive (m_pOutputPorts[i], &nOpcode, Buffer, sizeof Buffer,
								&nBytes, &nTimestamp) > 0)
				{
					bReceived = true;
					if (nOpcode != AMIDI_OPCODE_DATA || nBytes == 0)
					{
						continue;
					}

					host_midi_trace_message ("in ", GetName (), i, Buffer, nBytes);
					m_Encoder[i].Encode (i, Buffer, nBytes, [this] (const u8 *pPacket) { Deliver (pPacket); });
				}
			}

			if (!bReceived)
			{
				usleep (1000);
			}
		}
	}

private:
	static const int MaxCables = 16;

	AMidiDevice *m_pDevice = nullptr;
	int m_nID = -1;

	AMidiOutputPort *m_pOutputPorts[MaxCables] = {};	// from the device
	int m_nOutputPorts = 0;
	AMidiInputPort *m_pInputPorts[MaxCables] = {};		// to the device
	int m_nInputPorts = 0;

	CPacketEncoder m_Encoder[MaxCables];			// bytes to packets
	CPacketDecoder m_Decoder;				// packets to messages
	std::mutex m_SendLock;

	std::atomic<bool> m_bRunning {false};
	std::thread m_Reader;
};

static CAMidiDevice *FindDevice (int nID)
{
	for (CHostMIDIDevice *pDevice : g_HostMIDIDevices)
	{
		CAMidiDevice *pAMidi = dynamic_cast<CAMidiDevice *> (pDevice);
		if (pAMidi && pAMidi->IsConnected () && pAMidi->GetID () == nID)
		{
			return pAMidi;
		}
	}

	return nullptr;
}

// from MDTActivity (Java, the UI thread)
extern "C" JNIEXPORT void JNICALL
Java_org_mdtport_microdexedtouch_MDTActivity_nativeMidiDeviceOpened (JNIEnv *pEnv, jclass Class,
								      jobject Device, jint nID, jstring Name)
{
	const char *pName = pEnv->GetStringUTFChars (Name, nullptr);

	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

	// a device that comes back by the same name is reused (as on Linux)
	CAMidiDevice *pDevice = nullptr;
	for (CHostMIDIDevice *pOld : g_HostMIDIDevices)
	{
		CAMidiDevice *pAMidi = dynamic_cast<CAMidiDevice *> (pOld);
		if (pAMidi && !pAMidi->IsConnected () && strcmp (pAMidi->GetName (), pName) == 0)
		{
			pDevice = pAMidi;
			break;
		}
	}
	if (!pDevice)
	{
		pDevice = new CAMidiDevice (pName);
		pDevice->SetConnected (false);
		g_HostMIDIDevices.push_back (pDevice);
	}

	if (pDevice->Open (pEnv, Device, nID))
	{
		pDevice->SetConnected (true);
	}
	else
	{
		LOGWARN ("Cannot open \"%s\"", pName);
	}

	pEnv->ReleaseStringUTFChars (Name, pName);
}

extern "C" JNIEXPORT void JNICALL
Java_org_mdtport_microdexedtouch_MDTActivity_nativeMidiDeviceClosed (JNIEnv *pEnv, jclass Class, jint nID)
{
	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

	CAMidiDevice *pDevice = FindDevice (nID);
	if (pDevice)
	{
		pDevice->SetConnected (false);		// CMDTUSBMIDI lets the sketch know
		pDevice->Close ();
		LOGNOTE ("\"%s\" gone", pDevice->GetName ());
	}
}
