// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_output.h : firmware output (unified_seq_output.cpp)
// ============================================================================
#pragma once
#include "sequencer/unified_seq_engine.h"


// The output that sends to the MDT instruments and MIDI ports
UseqOutput* useq_firmware_output();

// A sequencer FX currently replaces the voice of this Dexed instance
bool useq_voice_override_active(uint8_t dexedIndex);
