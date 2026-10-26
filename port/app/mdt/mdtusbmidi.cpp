//
// mdtusbmidi.cpp
//
#include "mdtusbmidi.h"
#include <USBHost_t36.h>
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/string.h>
#include <circle/util.h>
#include <circle/synchronize.h>

static const char From[] = "usbmidi";

static const unsigned MaxDeviceNumber = 16;	// "umidi1".."umidi16" scanned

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
	if (m_pUSBHCI->UpdatePlugAndPlay ())
	{
		ScanDevices ();
	}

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

void CMDTUSBMIDI::ScanDevices (void)
{
	for (unsigned nNumber = 1; nNumber <= MaxDeviceNumber; nNumber++)
	{
		CString Name;
		Name.Format ("umidi%u", nNumber);
		CUSBMIDIDevice *pUSBDevice =
			(CUSBMIDIDevice *) CDeviceNameService::Get ()->GetDevice (Name, FALSE);
		if (!pUSBDevice)
		{
			continue;
		}

		TSlot *pFree = nullptr;
		boolean bKnown = FALSE;
		for (unsigned i = 0; i < m_nSlots; i++)
		{
			bKnown |= m_Slots[i].pUSBDevice == pUSBDevice;
			if (!pFree && !m_Slots[i].pUSBDevice)
			{
				pFree = &m_Slots[i];
			}
		}

		if (bKnown)
		{
			continue;
		}

		if (!pFree)
		{
			CLogger::Get ()->Write (From, LogWarning, "%s: no free MIDIDevice", (const char *) Name);

			continue;
		}

		pFree->pUSBDevice = pUSBDevice;
		pFree->nDeviceNumber = nNumber;
		pFree->hRemoved = pUSBDevice->RegisterRemovedHandler (DeviceRemovedHandler, pFree);
		pUSBDevice->RegisterPacketHandler (PacketHandler, pFree);
		pFree->pMIDIDevice->setDeviceInfo (pUSBDevice->GetProperty (CDevice::PropertyVendor),
						   pUSBDevice->GetProperty (CDevice::PropertyProduct),
						   pUSBDevice->GetProperty (CDevice::PropertySerialNumber));
		pFree->pMIDIDevice->setConnected (true);

		CLogger::Get ()->Write (From, LogNotice, "%s connected as MIDIDevice %u",
					(const char *) Name, (unsigned) (pFree - m_Slots) + 1);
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

// pPacket points to the data bytes of a 4 byte USB MIDI event packet in
// Circle's receive buffer; the header (cable, code index) is right before
// it. The whole packet goes to the MIDIDevice, whose parser needs the code
// index (e.g. for sysex).
void CMDTUSBMIDI::PacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength,
				 unsigned nDevice, void *pParam)
{
	TSlot *pSlot = static_cast<TSlot *> (pParam);

	uint32_t nEventPacket =   pPacket[-1]
				| (nLength > 0 ? pPacket[0] << 8 : 0)
				| (nLength > 1 ? pPacket[1] << 16 : 0)
				| (nLength > 2 ? (uint32_t) pPacket[2] << 24 : 0);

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

	CLogger::Get ()->Write (From, LogNotice, "umidi%u disconnected", pSlot->nDeviceNumber);
}
