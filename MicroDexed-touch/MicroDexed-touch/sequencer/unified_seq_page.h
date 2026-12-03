// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_sequencer.h : menu entry point (included by UI.cpp)
// ============================================================================
#pragma once
#include <stdint.h>

void UI_func_unified_sequencer(uint8_t param);

// For toggle_sequencer_play_status() (long press ENC_L) when the new
// sequencer is enabled: starts or stops it.
void useq_toggle_play(void);
