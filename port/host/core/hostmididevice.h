//
// hostmididevice.h
//
// The MIDI devices of the host builds as Circle USB MIDI devices (for
// CMDTUSBMIDI, hostmidi.cpp): the base class of the platform's devices
// (ALSA on Linux, linux/alsamidi.cpp) and the virtual ones, the list of
// devices and the conversion between MIDI bytes and USB MIDI event packets.
//
#ifndef _hostmididevice_h
#define _hostmididevice_h

#include <circle/usb/usbmidi.h>
#include <circle/types.h>
#include <mutex>
#include <string>
#include <vector>
#include <string.h>

void host_app_wake_sketch (void);	// hostapp.h
void host_audio_wake (void);		// hostaudio.h

// ---- devices ---------------------------------------------------------------------

class CHostMIDIDevice : public CUSBMIDIDevice
{
public:
	CHostMIDIDevice (const char *pName) : m_Name (pName) {}

	virtual const char *GetKind (void) const = 0;	// "alsa", "virtual", ...
	virtual std::string GetInfo (void) const	{ return ""; }	// for the status (" key=value ...")

	const char *GetProperty (TProperty Property) const override
	{
		return Property == PropertyProduct ? m_Name.c_str () : "";
	}

	const char *GetName (void) const	{ return m_Name.c_str (); }

	bool IsConnected (void) const		{ return __atomic_load_n (&m_bConnected, __ATOMIC_ACQUIRE); }
	void SetConnected (bool bConnected)	{ __atomic_store_n (&m_bConnected, bConnected, __ATOMIC_RELEASE); }

	// a received USB MIDI event packet to the registered handler
	void Deliver (const u8 *pPacket)
	{
		TMIDIPacketHandler *pHandler = __atomic_load_n (&m_pPacketHandler, __ATOMIC_ACQUIRE);
		if (pHandler)
		{
			u8 Packet[4];
			memcpy (Packet, pPacket, 4);
			// the idle audio graph renders again before the sketch can
			// see the message; timing clock and active sensing play
			// nothing (a clock master sends them all the time)
			const u8 ucCIN = Packet[0] & 0x0F;	// single byte: 0xF, or 0x5 (some devices)
			if (!((ucCIN == 0xF || ucCIN == 0x5) && (Packet[1] == 0xF8 || Packet[1] == 0xFE)))
			{
				host_audio_wake ();
			}
			(*pHandler) (Packet[0] >> 4, Packet + 1, 3, 0, m_pPacketParam);
			host_app_wake_sketch ();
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
	bool m_bConnected = true;		// atomic: the platform's thread sets it, the sketch reads it
};

// all devices ever seen; never deleted (CDevice pointers are kept elsewhere),
// a device that comes back by the same name is reused
extern std::recursive_mutex g_HostMIDIDeviceLock;
extern std::vector<CHostMIDIDevice *> g_HostMIDIDevices;

// "in"/"out" message of a device for --midi-trace (clock and active sensing
// left out)
void host_midi_trace_message (const char *pDirection, const char *pName, unsigned nCable,
			      const u8 *pMessage, long nLength);

// number of data bytes of a USB MIDI event packet by code index
static inline unsigned PacketBytes (u8 ucCIN, u8 ucStatus)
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

#endif
