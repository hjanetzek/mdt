//
// alsamidi.cpp
//
#include "alsamidi.h"
#include "hostmididevice.h"
#include <circle/logger.h>
#include <alsa/asoundlib.h>
#include <poll.h>
#include <algorithm>
#include <mutex>
#include <pthread.h>
#include <thread>
#include <unistd.h>
#include <vector>

LOGMODULE ("midi");

// ---- ALSA sequencer devices ----------------------------------------------------------

static snd_seq_t *s_pSeq = nullptr;
static std::mutex s_SeqLock;
static int s_nInPort = -1;
static int s_nOutPort = -1;
// the Teensy's own USB MIDI side (usbMIDI: a computer's MIDI port to MDT, e.g. a
// browser's Web MIDI for the web remote): its packet rings (teensycore/usb_midi.c)
static int s_nUSBInPort = -1;
static int s_nUSBOutPort = -1;
extern "C" int usb_midi_rx_packet (uint32_t n);
extern "C" int usb_midi_tx_packet (uint32_t *n);
static CPacketEncoder s_USBEncoder;		// sequencer events -> usbMIDI's packets (input thread)
static std::vector<std::string> s_ConnectPatterns;
static bool s_bConnectHardware = true;		// --midi-connect none: no client connected by MDT
static volatile bool s_bRescan = true;

class CALSAMIDIDevice : public CHostMIDIDevice
{
public:
	const char *GetKind (void) const override	{ return "alsa"; }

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
	bool m_bByHand = false;			// connected to our input by the client or aconnect, not by a scan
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
			host_midi_trace_message ("in ", GetName (), nCable, Buffer, nLength);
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
			host_midi_trace_message ("out", GetName (), nCable, pMessage, nBytes);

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
			int nResult = snd_seq_event_output_direct (s_pSeq, &Event);
			if (nResult < 0)
			{
				LOGWARN ("\"%s\" cable %u: %s", GetName (), nCable, snd_strerror (nResult));
			}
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
	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

	for (CHostMIDIDevice *pDevice : g_HostMIDIDevices)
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

	return s_bConnectHardware && snd_seq_client_info_get_card (pInfo) >= 0;		// hardware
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

		std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

		CALSAMIDIDevice *pDevice = nullptr;
		for (CHostMIDIDevice *pOld : g_HostMIDIDevices)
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
			g_HostMIDIDevices.push_back (pDevice);
		}

		pDevice->m_InPorts = InPorts;
		pDevice->m_OutPorts = OutPorts;
		for (int nPort : InPorts)
		{
			snd_seq_connect_from (s_pSeq, s_nInPort, nClient, nPort);
		}
		// a kernel client's port opens its device only while subscribed;
		// messages are still sent to one port each (direct, with destination)
		for (int nPort : OutPorts)
		{
			snd_seq_connect_to (s_pSeq, s_nOutPort, nClient, nPort);
		}
		pDevice->SetConnected (true);

		LOGNOTE ("ALSA client %d \"%s\": %zu in, %zu out", nClient, pName, InPorts.size (), OutPorts.size ());
	}

	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);
	for (CHostMIDIDevice *pDevice : g_HostMIDIDevices)
	{
		CALSAMIDIDevice *pALSA = dynamic_cast<CALSAMIDIDevice *> (pDevice);
		if (   pALSA && pALSA->IsConnected ()
		    && std::find (Present.begin (), Present.end (), pALSA->GetClient ()) == Present.end ())
		{
			// connected by hand (VMPK connects itself): not one a scan
			// takes, so it stays while its client is there
			snd_seq_client_info_t *pInfo;
			snd_seq_client_info_alloca (&pInfo);
			if (   pALSA->m_bByHand
			    && snd_seq_get_any_client_info (s_pSeq, pALSA->GetClient (), pInfo) >= 0)
			{
				continue;
			}

			pALSA->SetConnected (false);
			LOGNOTE ("ALSA client %d \"%s\" gone", pALSA->GetClient (), pALSA->GetName ());
		}
	}
}

static void InputThread (void)
{
	pthread_setname_np (pthread_self (), "mdt-alsa-midi");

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
				if (pEvent->dest.port == s_nUSBInPort && pEvent->dest.client == snd_seq_client_id (s_pSeq))
				{
					// to usbMIDI: bytes -> USB MIDI event packets into its receive ring
					u8 Buffer[1024];
					const u8 *pData = Buffer;
					long nLength;
					if (pEvent->type == SND_SEQ_EVENT_SYSEX)
					{
						pData = static_cast<const u8 *> (pEvent->data.ext.ptr);
						nLength = pEvent->data.ext.len;
					}
					else
					{
						static snd_midi_event_t *s_pDecoder;
						if (!s_pDecoder)
						{
							snd_midi_event_new (1024, &s_pDecoder);
							snd_midi_event_no_status (s_pDecoder, 1);
						}
						nLength = snd_midi_event_decode (s_pDecoder, Buffer, sizeof Buffer, pEvent);
					}
					if (nLength > 0)
					{
						host_midi_trace_message ("in ", "usbMIDI", 0, pData, nLength);
						s_USBEncoder.Encode (0, pData, nLength, [] (const u8 *p)
						{
							usb_midi_rx_packet (p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24);
						});
					}
				}
				else if (CALSAMIDIDevice *pDevice = FindALSADevice (pEvent->source.client))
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
						std::lock_guard<std::recursive_mutex> DeviceGuard (g_HostMIDIDeviceLock);
						CALSAMIDIDevice *pNew = new CALSAMIDIDevice (snd_seq_client_info_get_name (pInfo),
											     pEvent->source.client);
						pNew->m_InPorts.push_back (pEvent->source.port);
						pNew->m_bByHand = true;
						g_HostMIDIDevices.push_back (pNew);
						LOGNOTE ("ALSA client %d \"%s\" (connected by hand)", pEvent->source.client,
							 pNew->GetName ());
						pNew->Receive (pEvent);		// its first message too
					}
				}
				break;
			}
		}
	}
}

// usbMIDI's transmit ring -> "USB device out"'s subscribers, every 0.5 ms (the
// web remote's display stream comes in bursts of SysEx)
static void USBOutputThread (void)
{
	pthread_setname_np (pthread_self (), "mdt-usbmidi");
	CPacketDecoder Decoder;
	std::vector<u8> Packets;
	while (true)
	{
		uint32_t n;
		Packets.clear ();
		while (Packets.size () < 4 * 1024 && usb_midi_tx_packet (&n))
		{
			Packets.push_back (n & 0xFF);
			Packets.push_back (n >> 8 & 0xFF);
			Packets.push_back (n >> 16 & 0xFF);
			Packets.push_back (n >> 24 & 0xFF);
		}
		if (Packets.empty ())
		{
			usleep (500);
			continue;
		}
		std::lock_guard<std::mutex> Guard (s_SeqLock);
		Decoder.Decode (Packets.data (), Packets.size (), [] (unsigned nCable, const u8 *pMessage, unsigned nBytes)
		{
			host_midi_trace_message ("out", "usbMIDI", nCable, pMessage, nBytes);
			static snd_midi_event_t *s_pEncoder;
			if (!s_pEncoder)
			{
				snd_midi_event_new (1024, &s_pEncoder);
			}
			snd_seq_event_t Event;
			snd_seq_ev_clear (&Event);
			if (pMessage[0] == 0xF0)
			{
				snd_seq_ev_set_sysex (&Event, nBytes, (void *) pMessage);
			}
			else
			{
				snd_midi_event_reset_encode (s_pEncoder);
				if (snd_midi_event_encode (s_pEncoder, pMessage, nBytes, &Event) <= 0)
				{
					return;
				}
			}
			snd_seq_ev_set_source (&Event, s_nUSBOutPort);
			snd_seq_ev_set_subs (&Event);
			snd_seq_ev_set_direct (&Event);
			snd_seq_event_output_direct (s_pSeq, &Event);
		});
	}
}

bool host_midi_start (const char *pConnect)
{
	if (pConnect && strcmp (pConnect, "none") == 0)
	{
		s_bConnectHardware = false;	// only what is connected by hand (aconnect, the client itself)
	}
	else if (pConnect)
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
	// first: the web remote's page takes the first port whose name has "MicroDexed"
	s_nUSBInPort = snd_seq_create_simple_port (s_pSeq, "USB device in",
						   SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
						   SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	s_nUSBOutPort = snd_seq_create_simple_port (s_pSeq, "USB device out",
						    SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
						    SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	s_nInPort = snd_seq_create_simple_port (s_pSeq, "in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
						SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	s_nOutPort = snd_seq_create_simple_port (s_pSeq, "out", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
						 SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	snd_seq_connect_from (s_pSeq, s_nInPort, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);

	LOGNOTE ("ALSA sequencer client %d \"MicroDexed-touch\"", snd_seq_client_id (s_pSeq));

	std::thread (InputThread).detach ();
	std::thread (USBOutputThread).detach ();

	return true;
}

