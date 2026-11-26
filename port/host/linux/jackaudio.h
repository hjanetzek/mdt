//
// jackaudio.h
//
// JACK audio output of the Linux build: a client "microdexed-touch" with the
// ports out_l and out_r; CHostAudio renders in JACK's process callback at the
// server's rate (resampled, CHostAudio::RenderResampled()) and period size.
// The client is activated first, then connected: to the physical playback
// ports ("auto"), to the given ports ("L,R"), or not at all ("none", for
// zynthian or the user to route it). When the server goes away, the null
// output takes over (CHostAudio::RunNull()). Built when libjack is found
// (MDT_JACK).
//
#ifndef _jackaudio_h
#define _jackaudio_h

#include "hostaudio.h"

// false if no JACK server is reachable (none is started) or the client fails;
// pConnect: "auto", "none" or "PORT_L,PORT_R" (PORT_R optional)
bool jack_audio_start (CHostAudio *pAudio, const char *pConnect);

#endif
