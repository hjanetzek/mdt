//
// jackmidi.h
//
// JACK MIDI of the Linux build, on the JACK audio client (jackaudio.h): the
// ports midi_in and midi_out, one MIDI device "JACK MIDI" to MDT
// (hostmididevice.h), as an ALSA client is one: it takes a MIDIDevice slot
// (midi_usb_1..3) while one of its ports is connected, so MDT's MIDI
// settings apply to it as to any USB MIDI device.
//  - midi_in: the process callback copies the events into a lock-free ring
//    (no lock, no allocation) and posts a semaphore; the
//    thread mdt-jack-midi hands them to the device (the idle gate's wake,
//    the sketch's MIDIDevice queue, the sketch's wake), as the ALSA input
//    thread does. The semaphore is posted after the period is rendered:
//    MDT applies MIDI in its loop(), so the period's events reach the
//    synths before the next period renders, all at its start: late by the
//    period less the event's frame, the same for every period size
//    (LINUX_BUILD_PLAN.md "JACK MIDI").
//  - midi_out: MDT's messages to the device (its MIDI out and thru) go into
//    another ring, the process callback writes them at the period's start.
//  - Connections: "auto" connects midi_in to the physical MIDI capture
//    ports (a NetJACK2 slave's system:midi_capture_N; also ones registered
//    later), "none" nothing, else a comma separated list of ports: sources
//    to midi_in, destinations from midi_out.
//  - The idle suspend (jackaudio.cpp): while midi_in is connected (or with
//    "auto") the client stays active (a deactivated client receives nothing,
//    a note could not wake MDT, and its ports can't be connected): the
//    output is paused in the process callback instead.
// Built with MDT_JACK.
//
#ifndef _jackmidi_h
#define _jackmidi_h

#include <jack/jack.h>
#include <vector>

// before jack_audio_start(): pMode "on" (midi_in and midi_out), "in" (only
// midi_in) or "off"; pConnect "auto", "none" or PORTS (default none)
void jack_midi_configure (const char *pMode, const char *pConnect);

// before jack_activate(): registers the ports (as configured), adds them
// to *pPorts (the connections the suspend keeps)
void jack_midi_register (jack_client_t *pClient, std::vector<jack_port_t *> *pPorts);

// after jack_activate(): the connections, the input thread
void jack_midi_start (void);

// a port registered (jackaudio.cpp's registration callback, JACK's notification
// thread): auto connects physical MIDI capture ports that come later
void jack_midi_port_registration (jack_port_id_t nPort, int nRegister);

// the process callback, before rendering (real-time safe): reads midi_in
// into the ring, writes midi_out
void jack_midi_process (jack_nframes_t nFrames);
// the process callback, after rendering: hands the period's input on (the
// input thread), so MDT applies it before the next period, not while this
// one renders (a block boundary inside the period, unlike the others)
void jack_midi_process_end (void);

// the suspend (power thread): keep the client active (midi_in connected,
// or auto: a physical capture port may come; an inactive client's ports
// can't be connected)
bool jack_midi_keep_active (void);
// around jack_deactivate() ... the connections made again: the device's
// presence is not updated meanwhile (the server drops the connections)
void jack_midi_set_inactive (bool bInactive);

// the server went away (JACK's thread; no JACK calls)
void jack_midi_shutdown (void);

#endif
