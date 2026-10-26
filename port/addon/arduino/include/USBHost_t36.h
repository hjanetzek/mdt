//
// USBHost_t36.h
//
// The parts of Teensy's USBHost_t36 used by MicroDexed-touch. The Teensy
// USB host stack is replaced by Circle's: the board code connects Circle's
// USB MIDI devices to the MIDIDevice objects through their packet queues
// (MIDIDeviceBase::get(), rxPacket(), txPacket()). MIDIDeviceBase is the
// Teensy class with its transport replaced (mididevicebase.inc,
// usbhost.cpp). Hubs, HID, joysticks and keyboards are handled by Circle,
// their objects here never connect.
//
#ifndef _arduino_USBHost_t36_h
#define _arduino_USBHost_t36_h

#include "Arduino.h"

class USBHost
{
public:
	static void begin (void)	{}
	static void Task (void)		{}
};

class USBDriver
{
public:
	operator bool (void)		{ return false; }
	// as on the Teensy: nullptr while no device is connected
	const uint8_t *manufacturer (void) { return str (STR_MANUFACTURER); }
	const uint8_t *product (void)	{ return str (STR_PRODUCT); }
	const uint8_t *serialNumber (void) { return str (STR_SERIAL); }
	uint16_t idVendor (void)	{ return vid; }
	uint16_t idProduct (void)	{ return pid; }

	// port: set by the board's USB driver on connect (nullptr: disconnected)
	void setDeviceInfo (const char *pManufacturer, const char *pProduct,
			    const char *pSerial, uint16_t usVendor = 0, uint16_t usProduct = 0);

protected:
	USBDriver (void) {}

private:
	enum { STR_MANUFACTURER, STR_PRODUCT, STR_SERIAL, STR_COUNT, STR_LEN = 64 };
	const uint8_t *str (unsigned i)	{ return has_info ? strings[i] : nullptr; }

	bool has_info = false;
	uint8_t strings[STR_COUNT][STR_LEN] = {};
	uint16_t vid = 0, pid = 0;
};

class USBHIDInput
{
public:
	operator bool (void)		{ return false; }
	const uint8_t *manufacturer (void) { return nullptr; }
	const uint8_t *product (void)	{ return nullptr; }
	const uint8_t *serialNumber (void) { return nullptr; }
	uint16_t idVendor (void)	{ return 0; }
	uint16_t idProduct (void)	{ return 0; }
};

class USBHub : public USBDriver
{
public:
	USBHub (USBHost &host) {}
};

class USBHIDParser : public USBDriver
{
public:
	USBHIDParser (USBHost &host) {}
};

class JoystickController : public USBDriver, public USBHIDInput
{
public:
	enum joytype_t { UNKNOWN = 0 };

	JoystickController (USBHost &host) {}

	operator bool (void)		{ return false; }
	const uint8_t *manufacturer (void) { return nullptr; }
	const uint8_t *product (void)	{ return nullptr; }
	const uint8_t *serialNumber (void) { return nullptr; }
	uint16_t idVendor (void)	{ return 0; }
	uint16_t idProduct (void)	{ return 0; }

	bool available (void)		{ return false; }
	void joystickDataClear (void)	{}
	uint32_t getButtons (void)	{ return 0; }
	int getAxis (uint32_t index)	{ return 0; }
	uint64_t axisMask (void)	{ return 0; }
	uint64_t axisChangedMask (void)	{ return 0; }
	uint64_t axisChangeNotifyMask (void) { return 0; }
	void axisChangeNotifyMask (uint64_t notify_mask) {}
	joytype_t joystickType (void)	{ return UNKNOWN; }
};

class KeyboardController : public USBDriver
{
public:
	KeyboardController (USBHost &host) {}

	uint8_t getKey (void)		{ return 0; }
	uint8_t getModifiers (void)	{ return 0; }
	uint8_t getOemKey (void)	{ return 0; }
	void attachPress (void (*f) (int unicode)) {}
	void attachRelease (void (*f) (int unicode)) {}
	void attachRawPress (void (*f) (uint8_t keycode)) {}
	void attachRawRelease (void (*f) (uint8_t keycode)) {}
	void attachExtrasPress (void (*f) (uint32_t top, uint16_t code)) {}
	void attachExtrasRelease (void (*f) (uint32_t top, uint16_t code)) {}
	void LEDS (uint8_t leds)	{}
	uint8_t LEDS (void)		{ return 0; }
};

#include "mididevicebase.inc"

class MIDIDevice : public MIDIDeviceBase
{
public:
	MIDIDevice (USBHost &host) : MIDIDeviceBase (host) {}
};

class MIDIDevice_BigBuffer : public MIDIDeviceBase
{
public:
	MIDIDevice_BigBuffer (USBHost &host) : MIDIDeviceBase (host) {}
};

#endif
