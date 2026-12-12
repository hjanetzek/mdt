//
// jackmidi.cpp
//
#include "jackmidi.h"
#include "hostmididevice.h"
#include <circle/logger.h>
#include <jack/midiport.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <string.h>
#include <time.h>

LOGMODULE ("jackmidi");

static const size_t MaxMessage = 8192;		// larger events are dropped (a 32 voice bulk dump: 4104)

static bool s_bIn = true;			// jack_midi_configure()
static bool s_bOut = true;
static std::string s_Connect = "none";

static jack_client_t *s_pClient;
static jack_port_t *s_pIn;
static jack_port_t *s_pOut;
// a lock-free ring of messages for one writer and one reader thread: each
// record its size (16 bit) and its bytes, published as a whole (release /
// acquire; jack_ringbuffer leaves the ordering to the library, which TSan
// can't see and jack2's has had without barriers); static, so MDT's mlock
// covers it, no allocation
class CMessageRing
{
public:
	static const size_t Size = 64 * 1024;	// a power of 2

	// writer: false if there is no room (nothing written)
	bool Write (const void *pData, size_t nLength)
	{
		const size_t nHead = m_nHead.load (std::memory_order_relaxed);
		const size_t nTail = m_nTail.load (std::memory_order_acquire);
		if (nLength > 0xFFFF || Size - (nHead - nTail) < 2 + nLength)
		{
			return false;
		}
		const u8 Header[2] = {(u8) (nLength & 0xFF), (u8) (nLength >> 8)};
		Copy (nHead, Header, 2);
		Copy (nHead + 2, pData, nLength);
		m_nHead.store (nHead + 2 + nLength, std::memory_order_release);

		return true;
	}

	// reader: the next record's size, -1: none
	long Peek (void) const
	{
		const size_t nTail = m_nTail.load (std::memory_order_relaxed);
		if (m_nHead.load (std::memory_order_acquire) == nTail)
		{
			return -1;
		}

		return m_Data[nTail % Size] | m_Data[(nTail + 1) % Size] << 8;
	}

	// reader: the next record to pBuffer (nullptr: dropped)
	void Read (void *pBuffer)
	{
		const size_t nTail = m_nTail.load (std::memory_order_relaxed);
		const size_t nLength = (size_t) Peek ();
		u8 *p = static_cast<u8 *> (pBuffer);
		for (size_t i = 0; p && i < nLength; i++)
		{
			p[i] = m_Data[(nTail + 2 + i) % Size];
		}
		m_nTail.store (nTail + 2 + nLength, std::memory_order_release);
	}

private:
	void Copy (size_t nPos, const void *pData, size_t nLength)
	{
		const u8 *p = static_cast<const u8 *> (pData);
		const size_t nStart = nPos % Size;
		const size_t nFirst = nLength < Size - nStart ? nLength : Size - nStart;
		memcpy (m_Data + nStart, p, nFirst);
		memcpy (m_Data, p + nFirst, nLength - nFirst);
	}

	u8 m_Data[Size];
	std::atomic<size_t> m_nHead {0};		// written: the writer
	std::atomic<size_t> m_nTail {0};		// read: the reader
};

static CMessageRing s_InRing;			// process callback -> input thread
static CMessageRing s_OutRing;			// MDT (sketch thread) -> process callback
static sem_t s_Sem;				// posted by the process callback and the JACK callbacks
static bool s_bInPending = false;		// process callback: events in the ring, not posted yet

static std::atomic<bool> s_bShutdown {false};
static std::atomic<bool> s_bCheck {false};	// connections changed: the device's presence
static std::atomic<unsigned> s_nInEvents {0};
static std::atomic<unsigned> s_nInDropped {0};	// ring full or too large
static std::atomic<unsigned> s_nOutEvents {0};
static std::atomic<unsigned> s_nOutDropped {0};

// the device's presence vs the suspend's deactivation
static std::mutex s_ControlLock;
static bool s_bInactive = false;

// ports registered since (auto: physical MIDI captures to connect)
static std::mutex s_NewPortLock;
static std::vector<jack_port_id_t> s_NewPorts;

// ---- the device ----------------------------------------------------------------------

class CJACKMIDIDevice : public CHostMIDIDevice
{
public:
	CJACKMIDIDevice (void) : CHostMIDIDevice ("JACK MIDI") { SetConnected (false); }

	const char *GetKind (void) const override	{ return "jack"; }

	std::string GetInfo (void) const override
	{
		return   " in=" + std::to_string (s_nInEvents.load (std::memory_order_relaxed))
		       + " in_dropped=" + std::to_string (s_nInDropped.load (std::memory_order_relaxed))
		       + " out=" + std::to_string (s_nOutEvents.load (std::memory_order_relaxed))
		       + " out_dropped=" + std::to_string (s_nOutDropped.load (std::memory_order_relaxed));
	}

	// on the input thread
	void Receive (const u8 *pData, unsigned nLength)
	{
		host_midi_trace_message ("in ", GetName (), 0, pData, nLength);
		m_Encoder.Encode (0, pData, nLength, [this] (const u8 *pPacket) { Deliver (pPacket); });
	}

	// MDT's messages to the device (sketch thread): into the output ring
	boolean SendEventPackets (const u8 *pData, unsigned nLength) override
	{
		std::lock_guard<std::mutex> Guard (m_SendLock);	// one writer

		m_Decoder.Decode (pData, nLength, [this] (unsigned nCable, const u8 *pMessage, unsigned nBytes)
		{
			if (nCable != 0 || !s_pOut)
			{
				return;
			}
			host_midi_trace_message ("out", GetName (), nCable, pMessage, nBytes);

			if (nBytes > MaxMessage || !s_OutRing.Write (pMessage, nBytes))
			{
				s_nOutDropped.fetch_add (1, std::memory_order_relaxed);
			}
		});

		return TRUE;
	}

private:
	CPacketEncoder m_Encoder;		// bytes to packets
	CPacketDecoder m_Decoder;		// packets to messages
	std::mutex m_SendLock;
};

static CJACKMIDIDevice *s_pDevice;

// ---- the process callback (real-time) ------------------------------------------------

void jack_midi_process (jack_nframes_t nFrames)
{
	if (s_pIn)
	{
		void *pBuffer = jack_port_get_buffer (s_pIn, nFrames);
		const uint32_t nEvents = jack_midi_get_event_count (pBuffer);
		bool bAny = false;
		for (uint32_t i = 0; i < nEvents; i++)
		{
			jack_midi_event_t Event;
			if (jack_midi_event_get (&Event, pBuffer, i) != 0 || Event.size == 0)
			{
				continue;
			}

			if (Event.size > MaxMessage || !s_InRing.Write (Event.buffer, Event.size))
			{
				s_nInDropped.fetch_add (1, std::memory_order_relaxed);
				continue;
			}
			bAny = true;
		}
		s_bInPending |= bAny;		// posted after the period's rendering (jack_midi_process_end())
	}

	if (s_pOut)
	{
		void *pBuffer = jack_port_get_buffer (s_pOut, nFrames);
		jack_midi_clear_buffer (pBuffer);

		bool bFirst = true;
		long nSize;
		while ((nSize = s_OutRing.Peek ()) >= 0)
		{
			jack_midi_data_t *pData = jack_midi_event_reserve (pBuffer, 0, nSize);
			if (!pData)
			{
				if (!bFirst)
				{
					break;		// the buffer is full: the next period
				}
				s_nOutDropped.fetch_add (1, std::memory_order_relaxed);	// never fits
				s_OutRing.Read (nullptr);
				continue;
			}
			s_OutRing.Read (pData);
			s_nOutEvents.fetch_add (1, std::memory_order_relaxed);
			bFirst = false;
		}
	}
}

void jack_midi_process_end (void)
{
	if (s_bInPending)
	{
		s_bInPending = false;
		sem_post (&s_Sem);
	}
}

// ---- connections ----------------------------------------------------------------------

static void Connect (const char *pFrom, const char *pTo)
{
	int nResult = jack_connect (s_pClient, pFrom, pTo);
	if (nResult != 0 && nResult != EEXIST)
	{
		LOGWARN ("Cannot connect %s to %s", pFrom, pTo);

		return;
	}

	LOGNOTE ("%s -> %s", pFrom, pTo);
}

static bool IsPhysicalCapture (jack_port_t *pPort)
{
	return    pPort
	       && (jack_port_flags (pPort) & (JackPortIsPhysical | JackPortIsOutput))
			== (JackPortIsPhysical | JackPortIsOutput)
	       && strcmp (jack_port_type (pPort), JACK_DEFAULT_MIDI_TYPE) == 0
	       && !jack_port_is_mine (s_pClient, pPort);
}

static void ConnectPorts (void)
{
	if (s_Connect == "none")
	{
		return;
	}

	if (s_Connect == "auto")
	{
		if (!s_pIn)
		{
			return;
		}
		const char **ppPorts = jack_get_ports (s_pClient, nullptr, JACK_DEFAULT_MIDI_TYPE,
						       JackPortIsPhysical | JackPortIsOutput);
		if (!ppPorts || !ppPorts[0])
		{
			LOGNOTE ("No physical MIDI capture ports (yet)");
		}
		for (unsigned i = 0; ppPorts && ppPorts[i]; i++)
		{
			Connect (ppPorts[i], jack_port_name (s_pIn));
		}
		jack_free (ppPorts);

		return;
	}

	// PORTS: sources to midi_in, destinations from midi_out
	size_t nPos = 0;
	while (nPos <= s_Connect.size ())
	{
		size_t nEnd = s_Connect.find (',', nPos);
		if (nEnd == std::string::npos)
		{
			nEnd = s_Connect.size ();
		}
		std::string Name = s_Connect.substr (nPos, nEnd - nPos);
		nPos = nEnd + 1;
		if (Name.empty ())
		{
			continue;
		}

		jack_port_t *pPort = jack_port_by_name (s_pClient, Name.c_str ());
		if (!pPort || strcmp (jack_port_type (pPort), JACK_DEFAULT_MIDI_TYPE) != 0)
		{
			LOGWARN ("No MIDI port %s", Name.c_str ());
			continue;
		}
		if ((jack_port_flags (pPort) & JackPortIsOutput) && s_pIn)
		{
			Connect (Name.c_str (), jack_port_name (s_pIn));
		}
		else if ((jack_port_flags (pPort) & JackPortIsInput) && s_pOut)
		{
			Connect (jack_port_name (s_pOut), Name.c_str ());
		}
	}
}

// JACK's notification thread: no JACK calls here, the input thread does them
static void PortConnect (jack_port_id_t a, jack_port_id_t b, int nConnect, void *pParam)
{
	s_bCheck = true;
	sem_post (&s_Sem);
}

// from jackaudio.cpp's port registration callback (one per client): JACK's
// notification thread, no JACK calls here
void jack_midi_port_registration (jack_port_id_t nPort, int nRegister)
{
	if (!s_pDevice || !nRegister || s_Connect != "auto")
	{
		return;
	}

	{
		std::lock_guard<std::mutex> Guard (s_NewPortLock);
		s_NewPorts.push_back (nPort);
	}
	sem_post (&s_Sem);
}

bool jack_midi_keep_active (void)
{
	return s_pIn && !s_bShutdown && (s_Connect == "auto" || jack_port_connected (s_pIn) > 0);
}

void jack_midi_set_inactive (bool bInactive)
{
	if (!s_pDevice)
	{
		return;
	}

	{
		std::lock_guard<std::mutex> Guard (s_ControlLock);
		s_bInactive = bInactive;
	}
	if (!bInactive)
	{
		s_bCheck = true;
		sem_post (&s_Sem);
	}
}

void jack_midi_shutdown (void)
{
	if (!s_pDevice)
	{
		return;
	}

	s_bShutdown = true;
	sem_post (&s_Sem);
}

// ---- the input thread -----------------------------------------------------------------

static void InputThread (void)
{
	pthread_setname_np (pthread_self (), "mdt-jack-midi");

	static u8 Buffer[MaxMessage];
	unsigned nInDroppedLogged = 0, nOutDroppedLogged = 0;
	timespec LastLog;
	clock_gettime (CLOCK_MONOTONIC, &LastLog);

	while (true)
	{
		timespec Until;
		clock_gettime (CLOCK_REALTIME, &Until);
		Until.tv_sec += 1;
		sem_timedwait (&s_Sem, &Until);

		if (s_bShutdown)
		{
			s_pDevice->SetConnected (false);
			LOGNOTE ("Server gone, no JACK MIDI");

			return;
		}

		// the events, in order
		long nSize;
		while ((nSize = s_InRing.Peek ()) >= 0)
		{
			s_InRing.Read (Buffer);		// at most MaxMessage
			s_nInEvents.fetch_add (1, std::memory_order_relaxed);
			if (s_pDevice->IsConnected ())
			{
				s_pDevice->Receive (Buffer, nSize);
			}
		}

		// auto: physical MIDI capture ports that came later
		std::vector<jack_port_id_t> NewPorts;
		{
			std::lock_guard<std::mutex> Guard (s_NewPortLock);
			NewPorts.swap (s_NewPorts);
		}
		for (jack_port_id_t nPort : NewPorts)
		{
			jack_port_t *pPort = jack_port_by_id (s_pClient, nPort);
			if (s_pIn && IsPhysicalCapture (pPort))
			{
				Connect (jack_port_name (pPort), jack_port_name (s_pIn));
			}
		}

		// the device is there while a port is connected
		if (s_bCheck.exchange (false))
		{
			std::lock_guard<std::mutex> Guard (s_ControlLock);
			if (!s_bInactive)
			{
				const bool bConnected =    (s_pIn && jack_port_connected (s_pIn) > 0)
							|| (s_pOut && jack_port_connected (s_pOut) > 0);
				if (bConnected != s_pDevice->IsConnected ())
				{
					s_pDevice->SetConnected (bConnected);
					LOGNOTE ("Device \"%s\" %s", s_pDevice->GetName (),
						 bConnected ? "connected" : "gone (no connection)");
					if (bConnected)
					{
						host_app_wake_sketch ();	// its slot (CMDTUSBMIDI::ScanDevices())
					}
				}
			}
		}

		// drops logged at most every 10 s
		timespec Now;
		clock_gettime (CLOCK_MONOTONIC, &Now);
		if (Now.tv_sec - LastLog.tv_sec >= 10)
		{
			LastLog = Now;
			const unsigned nIn = s_nInDropped, nOut = s_nOutDropped;
			if (nIn != nInDroppedLogged || nOut != nOutDroppedLogged)
			{
				LOGWARN ("%u events in, %u out dropped (ring full or larger than %zu bytes)",
					 nIn - nInDroppedLogged, nOut - nOutDroppedLogged, MaxMessage);
				nInDroppedLogged = nIn;
				nOutDroppedLogged = nOut;
			}
		}
	}
}

// ---- start ---------------------------------------------------------------------------

void jack_midi_configure (const char *pMode, const char *pConnect)
{
	if (pMode)
	{
		s_bIn = strcmp (pMode, "off") != 0;
		s_bOut = strcmp (pMode, "on") == 0;
	}
	if (pConnect && *pConnect)
	{
		s_Connect = pConnect;
	}
}

void jack_midi_register (jack_client_t *pClient, std::vector<jack_port_t *> *pPorts)
{
	s_pClient = pClient;
	if (!s_bIn && !s_bOut)
	{
		return;
	}

	sem_init (&s_Sem, 0, 0);
	if (s_bIn)
	{
		s_pIn = jack_port_register (pClient, "midi_in", JACK_DEFAULT_MIDI_TYPE, JackPortIsInput, 0);
		if (!s_pIn)
		{
			LOGWARN ("Cannot register midi_in");
		}
		else
		{
			pPorts->push_back (s_pIn);
		}
	}
	if (s_bOut)
	{
		s_pOut = jack_port_register (pClient, "midi_out", JACK_DEFAULT_MIDI_TYPE, JackPortIsOutput, 0);
		if (!s_pOut)
		{
			LOGWARN ("Cannot register midi_out");
		}
		else
		{
			pPorts->push_back (s_pOut);
		}
	}
	if (!s_pIn && !s_pOut)
	{
		return;
	}

	s_pDevice = new CJACKMIDIDevice;
	{
		std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);
		g_HostMIDIDevices.push_back (s_pDevice);
	}

	jack_set_port_connect_callback (pClient, PortConnect, nullptr);
}

void jack_midi_start (void)
{
	if (!s_pDevice)
	{
		return;
	}

	LOGNOTE ("Ports%s%s, connect: %s", s_pIn ? " midi_in" : "", s_pOut ? " midi_out" : "", s_Connect.c_str ());
	ConnectPorts ();

	s_bCheck = true;
	std::thread (InputThread).detach ();
}
