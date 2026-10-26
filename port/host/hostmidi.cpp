//
// hostmidi.cpp
//
#include "hostmidi.h"
#include "mdtusbmidi.h"
#include <USBHost_t36.h>
#include <circle/logger.h>
#include <alsa/asoundlib.h>
#include <poll.h>
#include <sys/socket.h>
#include <algorithm>
#include <mutex>
#include <thread>
#include <vector>

LOGMODULE ("midi");

// ---- devices ---------------------------------------------------------------------

class CHostMIDIDevice : public CUSBMIDIDevice
{
public:
	CHostMIDIDevice (const char *pName) : m_Name (pName) {}

	const char *GetProperty (TProperty Property) const override
	{
		return Property == PropertyProduct ? m_Name.c_str () : "";
	}

	const char *GetName (void) const	{ return m_Name.c_str (); }

	bool IsConnected (void) const		{ return m_bConnected; }
	void SetConnected (bool bConnected)	{ m_bConnected = bConnected; }

	// a received USB MIDI event packet to the registered handler
	void Deliver (const u8 *pPacket)
	{
		TMIDIPacketHandler *pHandler = __atomic_load_n (&m_pPacketHandler, __ATOMIC_ACQUIRE);
		if (pHandler)
		{
			u8 Packet[4];
			memcpy (Packet, pPacket, 4);
			(*pHandler) (Packet[0] >> 4, Packet + 1, 3, 0, m_pPacketParam);
		}
	}

	void Removed (void)
	{
		RegisterPacketHandler (nullptr, nullptr);
		if (m_pRemovedHandler)
		{
			(*m_pRemovedHandler) (this, m_pRemovedContext);
			m_pRemovedHandler = nullptr;
		}
	}

private:
	std::string m_Name;
	volatile bool m_bConnected = true;
};

// all devices ever seen; never deleted (CDevice pointers are kept elsewhere),
// a device that comes back by the same name is reused
static std::recursive_mutex s_DeviceLock;
static std::vector<CHostMIDIDevice *> s_Devices;

// the sketch's MIDIDevice queues are filled from several threads
static std::mutex s_RxLock;

// number of data bytes of a USB MIDI event packet by code index
static unsigned PacketBytes (u8 ucCIN, u8 ucStatus)
{
	static const u8 Bytes[16] = {0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1};

	return ucCIN == 0 ? 0 : Bytes[ucCIN];
}

// MIDI bytes (complete messages or sysex chunks) to USB MIDI event packets
class CPacketEncoder
{
public:
	template <class TOutput>
	void Encode (unsigned nCable, const u8 *pData, unsigned nLength, TOutput Output)
	{
		for (unsigned i = 0; i < nLength; i++)
		{
			u8 c = pData[i];
			if (c >= 0xF8)				// real-time, anywhere
			{
				u8 Packet[4] = {(u8) (nCable << 4 | 0xF), c, 0, 0};
				Output (Packet);

				continue;
			}

			if (c == 0xF0)
			{
				m_bSysEx = true;
				m_nPending = 0;
			}

			if (m_bSysEx)
			{
				m_Pending[m_nPending++] = c;
				if (c == 0xF7)
				{
					u8 Packet[4] = {(u8) (nCable << 4 | (4 + m_nPending)),
							m_Pending[0], m_nPending > 1 ? m_Pending[1] : (u8) 0,
							m_nPending > 2 ? m_Pending[2] : (u8) 0};
					Output (Packet);
					m_bSysEx = false;
					m_nPending = 0;
				}
				else if (m_nPending == 3)
				{
					u8 Packet[4] = {(u8) (nCable << 4 | 0x4), m_Pending[0], m_Pending[1], m_Pending[2]};
					Output (Packet);
					m_nPending = 0;
				}

				continue;
			}

			if (c & 0x80)				// a message (complete, from ALSA)
			{
				unsigned nBytes;
				u8 ucCIN;
				if (c < 0xF0)
				{
					ucCIN = c >> 4;
					nBytes = ucCIN == 0xC || ucCIN == 0xD ? 2 : 3;
				}
				else
				{
					nBytes = c == 0xF1 || c == 0xF3 ? 2 : c == 0xF2 ? 3 : 1;
					ucCIN = nBytes == 2 ? 0x2 : nBytes == 3 ? 0x3 : 0x5;
				}

				u8 Packet[4] = {(u8) (nCable << 4 | ucCIN), c,
						i + 1 < nLength && nBytes > 1 ? pData[i + 1] : (u8) 0,
						i + 2 < nLength && nBytes > 2 ? pData[i + 2] : (u8) 0};
				Output (Packet);
				i += nBytes - 1;
			}
		}
	}

private:
	bool m_bSysEx = false;
	u8 m_Pending[3];
	unsigned m_nPending = 0;
};

// USB MIDI event packets to MIDI messages (per cable)
class CPacketDecoder
{
public:
	// pOutput (cable, message, length) for each complete message
	template <class TOutput>
	void Decode (const u8 *pPackets, unsigned nLength, TOutput Output)
	{
		for (unsigned i = 0; i + 4 <= nLength; i += 4)
		{
			const u8 *p = pPackets + i;
			unsigned nCable = p[0] >> 4;
			u8 ucCIN = p[0] & 0x0F;
			unsigned nBytes = PacketBytes (ucCIN, p[1]);
			if (nCable >= 16 || nBytes == 0)
			{
				continue;
			}

			std::vector<u8> &Message = m_Message[nCable];
			if (ucCIN == 0x4 || (ucCIN >= 0x5 && ucCIN <= 0x7 && (p[1] == 0xF0 || !Message.empty ())))
			{
				// sysex start / continue / end
				if (p[1] == 0xF0)
				{
					Message.clear ();
				}
				Message.insert (Message.end (), p + 1, p + 1 + nBytes);
				if (ucCIN != 0x4 || Message.back () == 0xF7)
				{
					Output (nCable, Message.data (), (unsigned) Message.size ());
					Message.clear ();
				}
			}
			else
			{
				Output (nCable, p + 1, nBytes);
			}
		}
	}

private:
	std::vector<u8> m_Message[16];
};

// ---- ALSA sequencer devices ----------------------------------------------------------

static snd_seq_t *s_pSeq = nullptr;
static std::mutex s_SeqLock;
static int s_nInPort = -1;
static int s_nOutPort = -1;
static std::vector<std::string> s_ConnectPatterns;
static volatile bool s_bRescan = true;

class CALSAMIDIDevice : public CHostMIDIDevice
{
public:
	CALSAMIDIDevice (const char *pName, int nClient) : CHostMIDIDevice (pName), m_nClient (nClient)
	{
		snd_midi_event_new (1024, &m_pEncoder);
		snd_midi_event_new (1024, &m_pDecoder);
		snd_midi_event_no_status (m_pDecoder, 1);
	}

	int GetClient (void) const		{ return m_nClient; }
	void SetClient (int nClient)		{ m_nClient = nClient; }

	// ports in cable order
	std::vector<int> m_InPorts;		// readable (from the device)
	std::vector<int> m_OutPorts;		// writable (to the device)

	// on the sequencer input thread (s_SeqLock held)
	void Receive (const snd_seq_event_t *pEvent)
	{
		unsigned nCable = 0;
		while (nCable < m_InPorts.size () && m_InPorts[nCable] != pEvent->source.port)
		{
			nCable++;
		}
		if (nCable >= m_InPorts.size ())
		{
			nCable = 0;		// connected by hand, port unknown
		}

		u8 Buffer[1024];
		long nLength;
		if (pEvent->type == SND_SEQ_EVENT_SYSEX)
		{
			nLength = pEvent->data.ext.len < sizeof Buffer ? pEvent->data.ext.len : sizeof Buffer;
			memcpy (Buffer, pEvent->data.ext.ptr, nLength);
		}
		else
		{
			nLength = snd_midi_event_decode (m_pDecoder, Buffer, sizeof Buffer, pEvent);
		}

		if (nLength > 0)
		{
			m_Encoder.Encode (nCable, Buffer, nLength, [this] (const u8 *pPacket) { Deliver (pPacket); });
		}
	}

	boolean SendEventPackets (const u8 *pData, unsigned nLength) override
	{
		std::lock_guard<std::mutex> Guard (s_SeqLock);

		m_Decoder.Decode (pData, nLength, [this] (unsigned nCable, const u8 *pMessage, unsigned nBytes)
		{
			if (nCable >= m_OutPorts.size ())
			{
				return;
			}

			snd_seq_event_t Event;
			snd_seq_ev_clear (&Event);
			if (pMessage[0] == 0xF0)
			{
				snd_seq_ev_set_sysex (&Event, nBytes, (void *) pMessage);
			}
			else
			{
				snd_midi_event_reset_encode (m_pEncoder);
				if (snd_midi_event_encode (m_pEncoder, pMessage, nBytes, &Event) <= 0)
				{
					return;
				}
			}

			snd_seq_ev_set_source (&Event, s_nOutPort);
			snd_seq_ev_set_dest (&Event, m_nClient, m_OutPorts[nCable]);
			snd_seq_ev_set_direct (&Event);
			snd_seq_event_output_direct (s_pSeq, &Event);
		});

		return TRUE;
	}

private:
	int m_nClient;
	snd_midi_event_t *m_pEncoder;		// messages to sequencer events
	snd_midi_event_t *m_pDecoder;		// sequencer events to bytes
	CPacketEncoder m_Encoder;		// bytes to packets
	CPacketDecoder m_Decoder;		// packets to messages
};

static CALSAMIDIDevice *FindALSADevice (int nClient)
{
	std::lock_guard<std::recursive_mutex> Guard (s_DeviceLock);

	for (CHostMIDIDevice *pDevice : s_Devices)
	{
		CALSAMIDIDevice *pALSA = dynamic_cast<CALSAMIDIDevice *> (pDevice);
		if (pALSA && pALSA->IsConnected () && pALSA->GetClient () == nClient)
		{
			return pALSA;
		}
	}

	return nullptr;
}

static bool WantClient (snd_seq_client_info_t *pInfo)
{
	int nClient = snd_seq_client_info_get_client (pInfo);
	const char *pName = snd_seq_client_info_get_name (pInfo);
	if (   nClient == snd_seq_client_id (s_pSeq)
	    || nClient == SND_SEQ_CLIENT_SYSTEM
	    || strcmp (pName, "Midi Through") == 0)
	{
		return false;
	}

	for (const std::string &Pattern : s_ConnectPatterns)
	{
		if (!Pattern.empty () && strstr (pName, Pattern.c_str ()))
		{
			return true;
		}
	}

	return snd_seq_client_info_get_card (pInfo) >= 0;		// hardware
}

// connect new clients, forget the ones that went away (s_SeqLock held)
static void ScanALSA (void)
{
	std::vector<int> Present;

	snd_seq_client_info_t *pClient;
	snd_seq_port_info_t *pPort;
	snd_seq_client_info_alloca (&pClient);
	snd_seq_port_info_alloca (&pPort);

	snd_seq_client_info_set_client (pClient, -1);
	while (snd_seq_query_next_client (s_pSeq, pClient) >= 0)
	{
		if (!WantClient (pClient))
		{
			continue;
		}

		int nClient = snd_seq_client_info_get_client (pClient);
		std::vector<int> InPorts, OutPorts;
		snd_seq_port_info_set_client (pPort, nClient);
		snd_seq_port_info_set_port (pPort, -1);
		while (snd_seq_query_next_port (s_pSeq, pPort) >= 0)
		{
			unsigned nCaps = snd_seq_port_info_get_capability (pPort);
			if (nCaps & SND_SEQ_PORT_CAP_NO_EXPORT)
			{
				continue;
			}
			int nPort = snd_seq_port_info_get_port (pPort);
			if ((nCaps & (SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ))
				== (SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ))
			{
				InPorts.push_back (nPort);
			}
			if ((nCaps & (SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE))
				== (SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE))
			{
				OutPorts.push_back (nPort);
			}
		}

		if (InPorts.empty () && OutPorts.empty ())
		{
			continue;
		}

		Present.push_back (nClient);
		if (FindALSADevice (nClient))
		{
			continue;
		}

		const char *pName = snd_seq_client_info_get_name (pClient);

		std::lock_guard<std::recursive_mutex> Guard (s_DeviceLock);

		CALSAMIDIDevice *pDevice = nullptr;
		for (CHostMIDIDevice *pOld : s_Devices)
		{
			CALSAMIDIDevice *pALSA = dynamic_cast<CALSAMIDIDevice *> (pOld);
			if (pALSA && !pALSA->IsConnected () && strcmp (pALSA->GetName (), pName) == 0)
			{
				pDevice = pALSA;		// came back
				pDevice->SetClient (nClient);
				break;
			}
		}
		if (!pDevice)
		{
			pDevice = new CALSAMIDIDevice (pName, nClient);
			s_Devices.push_back (pDevice);
		}

		pDevice->m_InPorts = InPorts;
		pDevice->m_OutPorts = OutPorts;
		for (int nPort : InPorts)
		{
			snd_seq_connect_from (s_pSeq, s_nInPort, nClient, nPort);
		}
		pDevice->SetConnected (true);

		LOGNOTE ("ALSA client %d \"%s\": %zu in, %zu out", nClient, pName, InPorts.size (), OutPorts.size ());
	}

	std::lock_guard<std::recursive_mutex> Guard (s_DeviceLock);
	for (CHostMIDIDevice *pDevice : s_Devices)
	{
		CALSAMIDIDevice *pALSA = dynamic_cast<CALSAMIDIDevice *> (pDevice);
		if (   pALSA && pALSA->IsConnected ()
		    && std::find (Present.begin (), Present.end (), pALSA->GetClient ()) == Present.end ())
		{
			pALSA->SetConnected (false);
			LOGNOTE ("ALSA client %d \"%s\" gone", pALSA->GetClient (), pALSA->GetName ());
		}
	}
}

static void InputThread (void)
{
	int nFDs = snd_seq_poll_descriptors_count (s_pSeq, POLLIN);
	std::vector<pollfd> FDs (nFDs);
	snd_seq_poll_descriptors (s_pSeq, FDs.data (), nFDs, POLLIN);

	while (true)
	{
		poll (FDs.data (), nFDs, 100);

		std::lock_guard<std::mutex> Guard (s_SeqLock);

		if (s_bRescan)
		{
			s_bRescan = false;
			ScanALSA ();
		}

		while (snd_seq_event_input_pending (s_pSeq, 1) > 0)
		{
			snd_seq_event_t *pEvent;
			if (snd_seq_event_input (s_pSeq, &pEvent) < 0)
			{
				break;
			}

			switch (pEvent->type)
			{
			case SND_SEQ_EVENT_CLIENT_START:
			case SND_SEQ_EVENT_CLIENT_EXIT:
			case SND_SEQ_EVENT_PORT_START:
			case SND_SEQ_EVENT_PORT_EXIT:
				s_bRescan = true;
				break;

			case SND_SEQ_EVENT_PORT_SUBSCRIBED:
			case SND_SEQ_EVENT_PORT_UNSUBSCRIBED:
			case SND_SEQ_EVENT_CLIENT_CHANGE:
			case SND_SEQ_EVENT_PORT_CHANGE:
				break;

			default:
				if (CALSAMIDIDevice *pDevice = FindALSADevice (pEvent->source.client))
				{
					pDevice->Receive (pEvent);
				}
				else if (pEvent->source.client != SND_SEQ_CLIENT_SYSTEM)
				{
					// connected by hand: a device of its own
					snd_seq_client_info_t *pInfo;
					snd_seq_client_info_alloca (&pInfo);
					if (snd_seq_get_any_client_info (s_pSeq, pEvent->source.client, pInfo) >= 0)
					{
						std::lock_guard<std::recursive_mutex> DeviceGuard (s_DeviceLock);
						CALSAMIDIDevice *pNew = new CALSAMIDIDevice (snd_seq_client_info_get_name (pInfo),
											     pEvent->source.client);
						pNew->m_InPorts.push_back (pEvent->source.port);
						s_Devices.push_back (pNew);
						LOGNOTE ("ALSA client %d \"%s\" (connected by hand)", pEvent->source.client,
							 pNew->GetName ());
					}
				}
				break;
			}
		}
	}
}

bool host_midi_start (const char *pConnect)
{
	if (pConnect)
	{
		std::string Patterns = pConnect;
		size_t nPos = 0;
		while (nPos <= Patterns.size ())
		{
			size_t nEnd = Patterns.find (',', nPos);
			if (nEnd == std::string::npos)
			{
				nEnd = Patterns.size ();
			}
			s_ConnectPatterns.push_back (Patterns.substr (nPos, nEnd - nPos));
			nPos = nEnd + 1;
		}
	}

	if (snd_seq_open (&s_pSeq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0)
	{
		LOGWARN ("No ALSA sequencer");

		return false;
	}

	snd_seq_set_client_name (s_pSeq, "MicroDexed-touch");
	s_nInPort = snd_seq_create_simple_port (s_pSeq, "in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
						SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	s_nOutPort = snd_seq_create_simple_port (s_pSeq, "out", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
						 SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	snd_seq_connect_from (s_pSeq, s_nInPort, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);

	LOGNOTE ("ALSA sequencer client %d \"MicroDexed-touch\"", snd_seq_client_id (s_pSeq));

	std::thread (InputThread).detach ();

	return true;
}

// ---- virtual devices (control port) ---------------------------------------------

class CVirtualMIDIDevice : public CHostMIDIDevice
{
public:
	CVirtualMIDIDevice (const char *pName) : CHostMIDIDevice (pName) {}

	void Bind (const sockaddr_in &Address, int hSocket)
	{
		m_Address = Address;
		m_hSocket = hSocket;
	}

	bool IsBoundTo (const sockaddr_in &Address) const
	{
		return    m_Address.sin_addr.s_addr == Address.sin_addr.s_addr
		       && m_Address.sin_port == Address.sin_port;
	}

	boolean SendEventPackets (const u8 *pData, unsigned nLength) override
	{
		std::string Message = "vmidi ";
		char Hex[3];
		for (unsigned i = 0; i < nLength; i++)
		{
			snprintf (Hex, sizeof Hex, "%02X", pData[i]);
			Message += Hex;
		}

		sendto (m_hSocket, Message.data (), Message.size (), 0, (const sockaddr *) &m_Address, sizeof m_Address);

		return TRUE;
	}

private:
	sockaddr_in m_Address = {};
	int m_hSocket = -1;
};

static CVirtualMIDIDevice *FindVirtualDevice (const sockaddr_in &Sender)
{
	for (CHostMIDIDevice *pDevice : s_Devices)
	{
		CVirtualMIDIDevice *pVirtual = dynamic_cast<CVirtualMIDIDevice *> (pDevice);
		if (pVirtual && pVirtual->IsConnected () && pVirtual->IsBoundTo (Sender))
		{
			return pVirtual;
		}
	}

	return nullptr;
}

void host_vmidi_command (const char *pArgs, const sockaddr_in &Sender, int hSocket, std::string *pReply)
{
	std::lock_guard<std::recursive_mutex> Guard (s_DeviceLock);

	if (strncmp (pArgs, "attach ", 7) == 0 && pArgs[7])
	{
		const char *pName = pArgs + 7;

		CVirtualMIDIDevice *pDevice = FindVirtualDevice (Sender);
		if (pDevice)
		{
			*pReply = "error: already attached";

			return;
		}

		for (CHostMIDIDevice *pOld : s_Devices)
		{
			CVirtualMIDIDevice *pVirtual = dynamic_cast<CVirtualMIDIDevice *> (pOld);
			if (pVirtual && !pVirtual->IsConnected () && strcmp (pVirtual->GetName (), pName) == 0)
			{
				pDevice = pVirtual;
				break;
			}
		}
		if (!pDevice)
		{
			pDevice = new CVirtualMIDIDevice (pName);
			s_Devices.push_back (pDevice);
		}

		pDevice->Bind (Sender, hSocket);
		pDevice->SetConnected (true);
		LOGNOTE ("Virtual device \"%s\" attached", pName);
		*pReply = "ok";
	}
	else if (strcmp (pArgs, "detach") == 0)
	{
		CVirtualMIDIDevice *pDevice = FindVirtualDevice (Sender);
		if (pDevice)
		{
			pDevice->SetConnected (false);
			LOGNOTE ("Virtual device \"%s\" detached", pDevice->GetName ());
		}
		*pReply = "ok";
	}
	else if (strncmp (pArgs, "send ", 5) == 0)
	{
		CVirtualMIDIDevice *pDevice = FindVirtualDevice (Sender);
		if (!pDevice)
		{
			*pReply = "error: not attached";

			return;
		}

		const char *p = pArgs + 5;
		u8 Packet[4];
		unsigned n = 0;
		while (p[0] && p[1])
		{
			if (p[0] == ' ')
			{
				p++;
				continue;
			}

			unsigned nByte;
			if (sscanf (p, "%2x", &nByte) != 1)
			{
				break;
			}
			p += 2;

			Packet[n++] = nByte;
			if (n == 4)
			{
				pDevice->Deliver (Packet);
				n = 0;
			}
		}
		*pReply = "ok";
	}
	else
	{
		*pReply = "error: vmidi attach NAME | send HEX | detach";
	}
}

void host_midi_status (std::string *pStatus)
{
	std::lock_guard<std::recursive_mutex> Guard (s_DeviceLock);

	for (CHostMIDIDevice *pDevice : s_Devices)
	{
		if (!pStatus->empty ())
		{
			*pStatus += "\n";
		}
		*pStatus += dynamic_cast<CVirtualMIDIDevice *> (pDevice) ? "virtual " : "alsa ";
		*pStatus += pDevice->GetName ();
		*pStatus += pDevice->IsConnected () ? "" : " (gone)";
	}

	if (pStatus->empty ())
	{
		*pStatus = "no devices";
	}

	// what the sketch sees (USBHost_t36 API)
	MIDIDeviceBase *pMIDIDevice;
	for (unsigned i = 0; (pMIDIDevice = MIDIDeviceBase::get (i)) != nullptr; i++)
	{
		const uint8_t *pProduct = pMIDIDevice->product ();
		*pStatus += "\nmidi_usb_" + std::to_string (i + 1) + ": "
			  + (pProduct ? std::string ("\"") + (const char *) pProduct + "\"" : "-");
	}
}

// ---- CMDTUSBMIDI (mdtusbmidi.h) on the host devices -------------------------------

CMDTUSBMIDI::CMDTUSBMIDI (CUSBHCIDevice *pUSBHCI)
:	m_pUSBHCI (pUSBHCI),
	m_pFilter (nullptr),
	m_pFilterParam (nullptr),
	m_nSlots (0),
	m_nReceived (0),
	m_nDropped (0)
{
	// the sketch's MIDIDevice objects are constructed statically, before
	for (MIDIDeviceBase *pDevice; m_nSlots < MaxSlots && (pDevice = MIDIDeviceBase::get (m_nSlots)); m_nSlots++)
	{
		TSlot *pSlot = &m_Slots[m_nSlots];
		pSlot->pThis = this;
		pSlot->pMIDIDevice = pDevice;
		pSlot->pUSBDevice = nullptr;
		pSlot->nDeviceNumber = 0;
		pSlot->hRemoved = 0;
	}
}

void CMDTUSBMIDI::Process (void)
{
	ScanDevices ();

	for (unsigned i = 0; i < m_nSlots; i++)
	{
		if (m_Slots[i].pUSBDevice)
		{
			SendQueued (&m_Slots[i]);
		}
	}
}

void CMDTUSBMIDI::SetFilter (TMDTMIDIPacketFilter *pFilter, void *pParam)
{
	m_pFilterParam = pParam;
	m_pFilter = pFilter;
}

CDevice *CMDTUSBMIDI::FindMIDIDevice (const CDevice *pFunction) const
{
	const char *pProduct = pFunction->GetProperty (CDevice::PropertyProduct);

	for (unsigned i = 0; i < m_nSlots; i++)
	{
		CUSBMIDIDevice *pUSBDevice = m_Slots[i].pUSBDevice;
		if (   pUSBDevice
		    && strcmp (pUSBDevice->GetProperty (CDevice::PropertyProduct), pProduct) == 0)
		{
			return pUSBDevice;
		}
	}

	return nullptr;
}

CDevice *CMDTUSBMIDI::FindMIDIDevice (const char *pProduct) const
{
	for (unsigned i = 0; i < m_nSlots; i++)
	{
		CUSBMIDIDevice *pUSBDevice = m_Slots[i].pUSBDevice;
		if (   pUSBDevice
		    && strstr (pUSBDevice->GetProperty (CDevice::PropertyProduct), pProduct) != nullptr)
		{
			return pUSBDevice;
		}
	}

	return nullptr;
}

boolean CMDTUSBMIDI::InjectPacket (CDevice *pMIDIDevice, const u8 *pPacket)
{
	for (unsigned i = 0; i < m_nSlots; i++)
	{
		if (   m_Slots[i].pUSBDevice != nullptr
		    && m_Slots[i].pUSBDevice == pMIDIDevice)
		{
			uint32_t nEventPacket =   pPacket[0] | pPacket[1] << 8
						| pPacket[2] << 16 | (uint32_t) pPacket[3] << 24;

			std::lock_guard<std::mutex> Guard (s_RxLock);

			return m_Slots[i].pMIDIDevice->rxPacket (nEventPacket);
		}
	}

	return FALSE;
}

boolean CMDTUSBMIDI::SendPackets (CDevice *pMIDIDevice, const u8 *pPackets, unsigned nLength)
{
	for (unsigned i = 0; i < m_nSlots; i++)
	{
		CUSBMIDIDevice *pUSBDevice = m_Slots[i].pUSBDevice;
		if (   pUSBDevice != nullptr
		    && pUSBDevice == pMIDIDevice)
		{
			return pUSBDevice->SendEventPackets (pPackets, nLength);
		}
	}

	return FALSE;
}

unsigned CMDTUSBMIDI::GetConnected (void) const
{
	unsigned n = 0;
	for (unsigned i = 0; i < m_nSlots; i++)
	{
		n += m_Slots[i].pUSBDevice != nullptr;
	}

	return n;
}

// the host devices to the slots: new ones get a free MIDIDevice (in order of
// appearance, as with USB plug and play), gone ones are removed
void CMDTUSBMIDI::ScanDevices (void)
{
	std::lock_guard<std::recursive_mutex> Guard (s_DeviceLock);

	for (unsigned i = 0; i < m_nSlots; i++)
	{
		CHostMIDIDevice *pDevice = static_cast<CHostMIDIDevice *> (m_Slots[i].pUSBDevice);
		if (pDevice && !pDevice->IsConnected ())
		{
			pDevice->Removed ();		// DeviceRemovedHandler()
		}
	}

	for (unsigned nIndex = 0; nIndex < s_Devices.size (); nIndex++)
	{
		CHostMIDIDevice *pDevice = s_Devices[nIndex];
		if (!pDevice->IsConnected ())
		{
			continue;
		}

		TSlot *pFree = nullptr;
		boolean bKnown = FALSE;
		for (unsigned i = 0; i < m_nSlots; i++)
		{
			bKnown |= m_Slots[i].pUSBDevice == pDevice;
			if (!pFree && !m_Slots[i].pUSBDevice)
			{
				pFree = &m_Slots[i];
			}
		}

		if (bKnown || !pFree)
		{
			continue;
		}

		pFree->pUSBDevice = pDevice;
		pFree->nDeviceNumber = nIndex + 1;
		pFree->hRemoved = pDevice->RegisterRemovedHandler (DeviceRemovedHandler, pFree);
		pDevice->RegisterPacketHandler (PacketHandler, pFree);
		pFree->pMIDIDevice->setDeviceInfo (pDevice->GetProperty (CDevice::PropertyVendor),
						   pDevice->GetProperty (CDevice::PropertyProduct),
						   pDevice->GetProperty (CDevice::PropertySerialNumber));
		pFree->pMIDIDevice->setConnected (true);

		LOGNOTE ("\"%s\" connected as MIDIDevice %u", pDevice->GetName (), (unsigned) (pFree - m_Slots) + 1);
	}
}

void CMDTUSBMIDI::SendQueued (TSlot *pSlot)
{
	u8 Buffer[64];
	unsigned nLength = 0;
	uint32_t nPacket;
	while (pSlot->pMIDIDevice->txPacket (&nPacket))
	{
		Buffer[nLength++] = nPacket & 0xFF;
		Buffer[nLength++] = (nPacket >> 8) & 0xFF;
		Buffer[nLength++] = (nPacket >> 16) & 0xFF;
		Buffer[nLength++] = nPacket >> 24;

		if (nLength == sizeof Buffer)
		{
			pSlot->pUSBDevice->SendEventPackets (Buffer, nLength);
			nLength = 0;
		}
	}

	if (nLength)
	{
		pSlot->pUSBDevice->SendEventPackets (Buffer, nLength);
	}
}

// as on the Pi: pPacket points to the data bytes, the header is before it
void CMDTUSBMIDI::PacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength,
				 unsigned nDevice, void *pParam)
{
	TSlot *pSlot = static_cast<TSlot *> (pParam);

	CMDTUSBMIDI *pThis = pSlot->pThis;
	if (   pThis->m_pFilter != nullptr
	    && pSlot->pUSBDevice != nullptr
	    && !(*pThis->m_pFilter) (pSlot->pUSBDevice, pPacket - 1, pThis->m_pFilterParam))
	{
		return;
	}

	uint32_t nEventPacket =   pPacket[-1]
				| (nLength > 0 ? pPacket[0] << 8 : 0)
				| (nLength > 1 ? pPacket[1] << 16 : 0)
				| (nLength > 2 ? (uint32_t) pPacket[2] << 24 : 0);

	std::lock_guard<std::mutex> Guard (s_RxLock);
	if (pSlot->pMIDIDevice->rxPacket (nEventPacket))
	{
		pSlot->pThis->m_nReceived++;
	}
	else
	{
		pSlot->pThis->m_nDropped++;
	}
}

void CMDTUSBMIDI::DeviceRemovedHandler (CDevice *pDevice, void *pContext)
{
	TSlot *pSlot = static_cast<TSlot *> (pContext);

	pSlot->pMIDIDevice->setConnected (false);
	pSlot->pMIDIDevice->setDeviceInfo (nullptr, nullptr, nullptr);
	pSlot->pUSBDevice = nullptr;

	LOGNOTE ("\"%s\" disconnected", pDevice->GetProperty (CDevice::PropertyProduct));
}
