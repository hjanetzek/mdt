//
// hidraw.h
//
// A real Maschine Jam through /dev/hidrawN (Linux build): needs read/write
// access, e.g. the udev rule KERNEL=="hidraw*", ATTRS{idVendor}=="17cc",
// MODE="0666"; plugging in and out works while MDT runs. Hands the device
// to the HID core (core/hosthid.h).
//
#ifndef _hidraw_h
#define _hidraw_h

// looks for a Jam once a second, in a thread of its own
void host_hidraw_start (void);

#endif
