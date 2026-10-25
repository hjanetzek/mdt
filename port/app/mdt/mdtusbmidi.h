//
// mdtusbmidi.h
//
// USB MIDI host for MicroDexed-touch: Circle's USB MIDI devices ("umidiN",
// plug and play) are assigned to the sketch's USBHost_t36 MIDIDevice
// objects (midi_usb_1..3) in plug-in order. Received USB MIDI event packets
// go unchanged into the MIDIDevice's queue (parsed by the Teensy code);
// Process() sends what the sketch queued. Process() runs on core 0 at task
// level (after loop() and from yield()/delay()).
//
#ifndef _mdtusbmidi_h
#define _mdtusbmidi_h

#include <circle/usb/usbhcidevice.h>
#include <circle/usb/usbmidi.h>
#include <circle/device.h>
#include <circle/types.h>

class MIDIDeviceBase;

// sees every received USB MIDI event packet (header, 3 bytes) of the MIDI
// device pMIDIDevice ("umidiN") before the sketch, may change it; FALSE
// drops it (USB IRQ context)
typedef boolean TMDTMIDIPacketFilter (CDevice *pMIDIDevice, u8 *pPacket, void *pParam);

class CMDTUSBMIDI
{
public:
	CMDTUSBMIDI (CUSBHCIDevice *pUSBHCI);

	void Process (void);

	void SetFilter (TMDTMIDIPacketFilter *pFilter, void *pParam);

	// the connected MIDI device of the same USB device as pFunction (same
	// vendor, product and serial number), 0 if none
	CDevice *FindMIDIDevice (const CDevice *pFunction) const;
	// the first connected MIDI device whose product name contains pProduct
	CDevice *FindMIDIDevice (const char *pProduct) const;

	// a USB MIDI event packet to the sketch as if pMIDIDevice had sent it
	// (task level)
	boolean InjectPacket (CDevice *pMIDIDevice, const u8 *pPacket);

	// USB MIDI event packets to pMIDIDevice
	boolean SendPackets (CDevice *pMIDIDevice, const u8 *pPackets, unsigned nLength);

	unsigned GetConnected (void) const;
	unsigned GetReceived (void) const	{ return m_nReceived; }
	unsigned GetDropped (void) const	{ return m_nDropped; }

private:
	struct TSlot
	{
		CMDTUSBMIDI *pThis;
		MIDIDeviceBase *pMIDIDevice;	// the sketch's object
		CUSBMIDIDevice *pUSBDevice;	// 0: not connected
		unsigned nDeviceNumber;		// "umidiN"
		CDevice::TRegistrationHandle hRemoved;
	};

	void ScanDevices (void);
	void SendQueued (TSlot *pSlot);

	static void PacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength,
				   unsigned nDevice, void *pParam);
	static void DeviceRemovedHandler (CDevice *pDevice, void *pContext);

private:
	CUSBHCIDevice *m_pUSBHCI;

	TMDTMIDIPacketFilter *m_pFilter;
	void *m_pFilterParam;

	static const unsigned MaxSlots = 8;
	TSlot m_Slots[MaxSlots];
	unsigned m_nSlots;

	volatile unsigned m_nReceived;
	volatile unsigned m_nDropped;
};

#endif
