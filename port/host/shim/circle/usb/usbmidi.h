//
// circle/usb/usbmidi.h (Linux host build): a MIDI device of the desktop
// (an ALSA sequencer client or a virtual device, see host/hostmidi.cpp),
// exchanging USB MIDI event packets like Circle's CUSBMIDIDevice
//
#ifndef _circle_usb_usbmidi_h
#define _circle_usb_usbmidi_h

#include <circle/device.h>
#include <circle/types.h>

// pPacket: the 3 data bytes of a USB MIDI event packet, the header (cable,
// code index) is at pPacket[-1]
typedef void TMIDIPacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength,
				 unsigned nDevice, void *pParam);

class CUSBMIDIDevice : public CDevice
{
public:
	virtual boolean SendEventPackets (const u8 *pData, unsigned nLength) = 0;

	void RegisterPacketHandler (TMIDIPacketHandler *pHandler, void *pParam)
	{
		m_pPacketParam = pParam;
		__atomic_store_n (&m_pPacketHandler, pHandler, __ATOMIC_RELEASE);
	}

	TRegistrationHandle RegisterRemovedHandler (TRemovedHandler *pHandler, void *pContext)
	{
		m_pRemovedHandler = pHandler;
		m_pRemovedContext = pContext;
		return this;
	}

protected:
	TMIDIPacketHandler *volatile m_pPacketHandler = nullptr;
	void *m_pPacketParam = nullptr;
	TRemovedHandler *m_pRemovedHandler = nullptr;
	void *m_pRemovedContext = nullptr;
};

#endif
