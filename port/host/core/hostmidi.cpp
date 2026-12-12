//
// hostmidi.cpp
//
#include "hostmidi.h"
#include "hostmididevice.h"
#include "mdtusbmidi.h"
#include <USBHost_t36.h>
#include <circle/logger.h>
#include <sys/socket.h>
#include <algorithm>
#include <mutex>
#include <vector>

LOGMODULE ("midi");

std::recursive_mutex g_HostMIDIDeviceLock;
std::vector<CHostMIDIDevice *> g_HostMIDIDevices;

// the sketch's MIDIDevice queues are filled from several threads
static std::mutex g_HostMIDIRxLock;

static bool s_bTrace = false;			// --midi-trace

void host_midi_trace_message (const char *pDirection, const char *pName, unsigned nCable, const u8 *pMessage, long nLength)
{
	if (!s_bTrace || pMessage[0] == 0xF8 || pMessage[0] == 0xFE)
	{
		return;
	}

	std::string Hex;
	char Byte[4];
	for (long i = 0; i < nLength && i < 64; i++)
	{
		snprintf (Byte, sizeof Byte, " %02X", pMessage[i]);
		Hex += Byte;
	}
	LOGNOTE ("%s \"%s\" cable %u:%s%s", pDirection, pName, nCable, Hex.c_str (), nLength > 64 ? " ..." : "");
}

void host_midi_trace (bool bOn)
{
	s_bTrace = bOn;
}

// ---- virtual devices (control port) ---------------------------------------------

class CVirtualMIDIDevice : public CHostMIDIDevice
{
public:
	CVirtualMIDIDevice (const char *pName) : CHostMIDIDevice (pName) {}

	const char *GetKind (void) const override	{ return "virtual"; }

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
	for (CHostMIDIDevice *pDevice : g_HostMIDIDevices)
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
	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

	if (strncmp (pArgs, "attach ", 7) == 0 && pArgs[7])
	{
		const char *pName = pArgs + 7;

		CVirtualMIDIDevice *pDevice = FindVirtualDevice (Sender);
		if (pDevice)
		{
			*pReply = "error: already attached";

			return;
		}

		for (CHostMIDIDevice *pOld : g_HostMIDIDevices)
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
			g_HostMIDIDevices.push_back (pDevice);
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
	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

	for (CHostMIDIDevice *pDevice : g_HostMIDIDevices)
	{
		if (!pStatus->empty ())
		{
			*pStatus += "\n";
		}
		*pStatus += pDevice->GetKind ();
		*pStatus += " ";
		*pStatus += pDevice->GetName ();
		*pStatus += pDevice->IsConnected () ? "" : " (gone)";
		*pStatus += pDevice->GetInfo ();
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
	std::lock_guard<std::recursive_mutex> Guard (g_HostMIDIDeviceLock);

	for (unsigned i = 0; i < m_nSlots; i++)
	{
		CHostMIDIDevice *pDevice = static_cast<CHostMIDIDevice *> (m_Slots[i].pUSBDevice);
		if (pDevice && !pDevice->IsConnected ())
		{
			pDevice->Removed ();		// DeviceRemovedHandler()
		}
	}

	for (unsigned nIndex = 0; nIndex < g_HostMIDIDevices.size (); nIndex++)
	{
		CHostMIDIDevice *pDevice = g_HostMIDIDevices[nIndex];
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

	uint32_t nEventPacket =   pPacket[-1]
				| (nLength > 0 ? pPacket[0] << 8 : 0)
				| (nLength > 1 ? pPacket[1] << 16 : 0)
				| (nLength > 2 ? (uint32_t) pPacket[2] << 24 : 0);

	std::lock_guard<std::mutex> Guard (g_HostMIDIRxLock);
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
