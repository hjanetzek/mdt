//
// hosthid.h
//
// HID controllers of the Linux host build, for MicroDexed-touch's HID
// controller support (maschine_jam.cpp: the Maschine Jam, 17cc:1500), the
// counterpart of the Pi's USB host transport (app/mdt/mdtjam.cpp):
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

// a "vhid ..." command from the control port (without "vhid ")
void host_vhid_command (const char *pArgs, const sockaddr_in &Sender, int hSocket, std::string *pReply);

// attach / detach and input reports to MDT; in the sketch's loop
void host_hid_process (void);

#endif
