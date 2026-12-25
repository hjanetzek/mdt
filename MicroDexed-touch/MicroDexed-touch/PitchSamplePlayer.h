#ifndef PitchSamplePlayer_h
#define PitchSamplePlayer_h

#include "Arduino.h"
#include "AudioStream.h"


typedef enum loop_type
{
    looptype_none,
    looptype_repeat,
    looptype_pingpong
} loop_type;

// A long file is played through a ring buffer: this head, then the frames (16 bit, interleaved).
// The main loop writes frames and "written", the audio update reads them and writes "played".
struct SampleStream {
    uint32_t frames;      // size of the ring
    uint32_t written;     // counted from the start of the file
    uint32_t played;
    uint32_t ended;       // 1: nothing follows
    int16_t* data() { return (int16_t*)(this + 1); }
};

class PitchSamplePlayer : public AudioStream {
public:
    // Constructor
    PitchSamplePlayer();

    // Play a sample from a given memory address.
    // numFrames = number of frames (not samples!), so for stereo numFrames = totalSamples / 2
    void play(int16_t* data, uint32_t numFrames, uint8_t numChannels);

    // Play a raw sample (length = total number of samples, not frames)
    void playRaw(int16_t* data, uint32_t totalLength, uint8_t numChannels);

    // Play from a ring buffer that the caller fills until the end; it must live until stop()
    void playStream(SampleStream* stream, uint8_t numChannels);

    // Stop playback
    void stop();

    // Check if the player is currently playing
    bool isPlaying();

    // the sample it plays lies in data .. data + bytes (see sample_release())
    bool reads(const void* data, size_t bytes) const {
        const uint8_t* p = (const uint8_t*)sampleData;
        return p != nullptr && p >= (const uint8_t*)data && p < (const uint8_t*)data + bytes;
    }

    // Set the pitch multiplier (1.0 is original pitch, 2.0 is one octave up)
    void setPlaybackRate(float pitchMultiplier);

    bool enableInterpolation(bool enable);

    void setLoopType(loop_type t);

    void setLoopStart(uint32_t loop_start);

    void setLoopFinish(uint32_t loop_finish);

    // Enable or disable interpolation


    // Enable or disable looping
    void setLooping(bool enable);

    // Alt group helpers (used by voice allocation logic)
    void setVoiceGroup(uint8_t group);
    uint8_t getVoiceGroup() const;
    uint32_t getPlayStartTime() const;

    // This is the main audio processing function called by the audio library
    virtual void update(void);

private:
    void updateStream();

    // The data buffer
    int16_t* sampleData;

    // Total number of frames (frame = all channels at a given time)
    uint32_t totalFrames;

    // Number of channels in the sample (1 = mono, 2 = stereo)
    uint8_t numChannels;

    // sampleData is a SampleStream (in the padding: costs no memory)
    bool streaming;

    // The current playback phase, a floating-point frame index
    float phase;
    // the loop, per player (were globals shared by all players: one
    // player's loop setting applied to all, and a data race when players
    // render on several cores)
    uint32_t loop_start_ = 0;
    uint32_t loop_finish_ = 0;
    loop_type loop_type_ = looptype_none;
    float phase_direction = 1.0f; // For ping-pong loop

    // The pitch multiplier
    float pitchMultiplier;

    // Flags
    bool playing;
    bool interpolationEnabled;
    bool loopingEnabled;

    // Voice allocation metadata (non-ISR critical)
    uint8_t voiceGroup;
    uint32_t playStartTime;
};

#endif
