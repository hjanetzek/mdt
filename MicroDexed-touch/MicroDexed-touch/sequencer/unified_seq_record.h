// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_record.h : live recording (main loop)
//
//  Records the selected track while the sequencer runs and REC is armed:
//    pattern track  into the pattern that is playing on it (loop recording,
//                   every pass adds to it)
//    tape track     linear onto the tape, segments are created on the way
//  Notes are stored at note-off with their real length. The track's REC
//  QUANTIZE moves the start to the grid; without quantize the micro timing
//  (tick) is kept. Controllers (CC, pitch bend, pressure) are recorded
//  unquantized; values equal to the previous one are skipped.
//
//  LIVE tracks: takes, as in the Live Sequencer. Every pass of the live
//  pattern is a take on its first empty layer; the layer is unmuted when it
//  gets its first event, after a pass with content the next pass goes to the
//  next empty layer. With all 4 layers used nothing more is recorded.
//  TAPE tracks: every recording session is a take on the first layer that is
//  empty on the whole tape (the Live Sequencer's song layers).
//  SONG tracks: one layer, recorded into the playing pattern.
//  Notes of the same pitch starting within 3 ticks (or a quarter of the
//  quantize grid) of a note already in
//  the layer are merged into it (louder velocity, longer length).
// ============================================================================
#pragma once
#include "sequencer/unified_seq_engine.h"


enum UseqStepAdvance : uint8_t { USEQ_STEPADV_KEEP = 0, USEQ_STEPADV_NEXT = 1 };

struct UseqRecConfig {
  uint8_t countInBars = 1;        // 0..2
  uint8_t recordControllers = 1;
  uint8_t stepAdvance = USEQ_STEPADV_NEXT;
};

class UseqRecorder {
public:
  UseqRecConfig cfg;

  void begin(UseqStore* st, UseqEngine* eng) { st_ = st; eng_ = eng; }
  void setArmed(bool a);
  bool armed() const { return armed_; }
  void setTrack(uint8_t t);
  uint8_t track() const { return track_; }
  bool recording() const;            // armed, running, count-in over

  // input (main loop); returns true if the event was recorded
  bool noteOn(uint8_t note, uint8_t vel);
  bool noteOff(uint8_t note);
  bool controlChange(uint8_t cc, uint8_t value);
  bool pitchBend(int16_t bend);
  bool channelPressure(uint8_t value);
  bool polyPressure(uint8_t note, uint8_t value);

  void service();                    // main loop: takes (pass / pattern changes), stop detection
  int8_t takeLayer() const { return takeLayer_; }        // -1: none free
  bool   takeActive() const;                             // the running take has events or held notes
  bool   discardTake();                                  // Live Sequencer: second tap on the track while recording
  bool   layersFull() const { return wasRecording_ && !takeSong_ && takeLayer_ < 0; }
  void stop();                       // closes notes still held
  uint16_t recordedNotes() const { return recorded_; }

private:
  struct Pos {
    bool     tape;
    uint8_t  pattern;     // pattern track: the playing pattern
    int32_t  abs;         // pattern: tick in the pattern; tape: tick on the tape
    int32_t  lenTicks;    // pattern length in ticks (pattern track)
  };
  struct Held {
    bool     used;
    uint8_t  note, vel;
    uint8_t  layer;       // the take it belongs to
    Pos      on;          // quantized start
    int32_t  raw;         // unquantized start (for the length)
  };

  bool position(Pos& p) const;
  int32_t quantize(const Pos& p, int32_t abs) const;
  bool insertAt(const Pos& p, int32_t abs, UseqNote n);   // n.step / n.tick set from abs
  bool recordController(UseqNoteKind kind, uint8_t num, uint8_t v1, uint8_t v2, uint16_t key);
  void updateTake(const Pos& p);         // new pass / new pattern: next take
  int8_t firstEmptyLayer(uint8_t pattern, uint8_t reserved) const;   // reserved: layers of takes still open
  bool takeEvent(uint8_t& layer);        // layer for an event now (false: all layers used)

  UseqStore* st_ = nullptr;
  UseqEngine* eng_ = nullptr;
  bool    armed_ = false;
  uint8_t track_ = 0;
  Held    held_[16] = {};
  uint16_t recorded_ = 0;

  // takes
  int32_t  passPos_ = -1;          // last step seen (pattern step or tape step)
  uint8_t  takePattern_ = USEQ_NONE;
  int8_t   takeLayer_ = -1;
  bool     takeUsed_ = false;      // the running take got events
  bool     takeTape_ = false;
  bool     takeSong_ = false;      // SONG track: layer 1, no takes
  int8_t   tapeLayer_ = -1;        // TAPE: layer of this recording session
  int8_t   firstEmptyTapeLayer() const;
  bool     mergeNearDuplicate(const Pos& p, int32_t abs, const UseqNote& n);
  bool     wasRecording_ = false;

  // controller thinning: last value per controller (CC 0..127, PB, AT)
  uint16_t lastCtl_[130];
};

extern UseqRecorder useqRecorder;
