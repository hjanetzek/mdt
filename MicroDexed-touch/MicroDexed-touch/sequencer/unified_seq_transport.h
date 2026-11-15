// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_transport.h : timer, transport and the hooks for the firmware
//
//
//    setup()          useq_setup();
//    loop()           useq_loop();
//    handleClock()    useq_midi_clock_in();     return;
//    handleStart()    useq_midi_start_in();     return;
//    handleContinue() useq_midi_continue_in();  return;
//    handleStop()     useq_midi_stop_in();      return;
//
//  midi_devices.cpp, at the top of handle_generic() (see unified_seq_input.h):
//    if (useq_midi_input(inChannel, (uint8_t)event, inData1, inData2)) return;
//
//  The UI calls useq_start() / useq_stop() / useq_set_bpm() directly.
// ============================================================================
#pragma once
#include "sequencer/unified_seq_engine.h"

void  useq_setup();                      // allocate data, connect output and timer
void  useq_loop();                       // main loop housekeeping

bool  useq_start(uint8_t fromRow = 0, uint8_t countInBars = 0);   // song from a row
bool  useq_start_pattern(uint8_t track, uint8_t pattern);
void  useq_stop();
bool  useq_running();

void  useq_set_bpm(float bpm);
float useq_get_bpm();
void  useq_set_clock_mode(UseqClockMode mode);

// incoming MIDI realtime (slave mode)
void  useq_midi_clock_in();
void  useq_clock_in_n(uint8_t n);       // n clocks at once (CV clock input)
void  useq_midi_start_in();
void  useq_midi_continue_in();
void  useq_midi_stop_in();
