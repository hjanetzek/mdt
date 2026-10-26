//
// sdlaudio.h
//
// SDL2 audio output of the Linux build: CHostAudio renders in SDL's callback.
//
#ifndef _sdlaudio_h
#define _sdlaudio_h

#include "hostaudio.h"

// false if there is no audio device
bool sdl_audio_start (CHostAudio *pAudio, unsigned nBufferFrames);

#endif
