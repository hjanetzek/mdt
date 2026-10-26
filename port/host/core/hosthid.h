//
// hosthid.h
//
// HID controllers of the host builds, for MicroDexed-touch's HID
// controller support (maschine_jam.cpp: the Maschine Jam, 17cc:1500), the
// counterpart of the Pi's USB host transport (app/mdt/mdtjam.cpp):
//  - the platform's real device (linux/hidraw.h), through host_hid_raw_*()
//  - virtual devices over the control port (test aid, e.g. a simulated
//    controller, tools/jam_sim.py):
//      vhid attach VVVV:PPPP  the sender becomes the HID device VVVV:PPPP
//      vhid send HEX          an input report (report ID first)
//      vhid detach
//    Output reports go to the sender as "vhid HEX" datagrams.
// Reports are handed over in the sketch's thread (host_hid_process()).
//
#ifndef _hosthid_h
#define _hosthid_h

#include <netinet/in.h>
#include <string>
#include <stdint.h>

// the platform's real Jam (any thread): attach with a function writing its
// output reports (false: a Jam, e.g. the virtual one, is attached already),
// then its input reports (report ID first), then detach
typedef bool THostHIDWrite (const uint8_t *pReport, unsigned nLength, void *pParam);
bool host_hid_raw_attach (THostHIDWrite *pWrite, void *pParam);
void host_hid_raw_report (const uint8_t *pReport, unsigned nLength);
void host_hid_raw_detach (void);

// a "vhid ..." command from the control port (without "vhid ")
void host_vhid_command (const char *pArgs, const sockaddr_in &Sender, int hSocket, std::string *pReply);

// attach / detach and input reports to MDT; in the sketch's loop
void host_hid_process (void);

#endif
