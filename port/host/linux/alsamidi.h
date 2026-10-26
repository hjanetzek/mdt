//
// alsamidi.h
//
// ALSA sequencer MIDI devices of the Linux build (hostmididevice.h): a
// client is a device, its ports are the cables (a USB MIDI device's ports
// are its cables, in order). Hardware clients are connected automatically,
// others whose name contains one of the patterns given to host_midi_start().
// Anything connected to the port "MicroDexed-touch:in" by hand works too.
//
#ifndef _alsamidi_h
#define _alsamidi_h

// ALSA sequencer client "MicroDexed-touch"; pConnect: comma separated name
// patterns of other clients to connect (nullptr: hardware only)
bool host_midi_start (const char *pConnect);

#endif
