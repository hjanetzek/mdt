//
// hostmidi.h
//
// MIDI devices of the Linux host build, behind the port's CMDTUSBMIDI
// (app/mdt/mdtusbmidi.h, implemented in hostmidi.cpp): each device is a
// "USB MIDI device" exchanging USB MIDI event packets, so the sketch's
// MIDIDevice objects (midi_usb_1..3) and controller code such as
// MDT's My Kontrol support (mykontrol.cpp) work as on the Pi.
//  - ALSA sequencer clients: a client is a device, its ports are the cables
//    (a USB MIDI device's ports are its cables, in order). Hardware clients
//    are connected automatically, others whose name contains one of the
//    patterns given to host_midi_start(). Anything connected to the port
//    "MicroDexed-touch:in" by hand works too.
//  - virtual devices over the control port (test aid, e.g. a simulated
//    controller, tools/mykontrol_sim.py):
//      vmidi attach NAME      the sender becomes the device NAME
//      vmidi send HEX         USB MIDI event packets from the device
//      vmidi detach
//    Packets to the device go to the sender as "vmidi HEX" datagrams.
//
#ifndef _hostmidi_h
#define _hostmidi_h

#include <netinet/in.h>
#include <string>

// ALSA sequencer client "MicroDexed-touch"; pConnect: comma separated name
// patterns of other clients to connect (nullptr: hardware only)
bool host_midi_start (const char *pConnect);

// log each message to and from ALSA devices (test aid)
void host_midi_trace (bool bOn);

// a "vmidi ..." command from the control port (without "vmidi ")
void host_vmidi_command (const char *pArgs, const sockaddr_in &Sender, int hSocket, std::string *pReply);

// the devices, for the control port ("midi")
void host_midi_status (std::string *pStatus);

#endif
