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

// open the sequencer page on a tab: 0 SONG, 1 CHAIN, 2 PATT, 3 LIVE, 4 TRACK, 5 MORE
void useq_open_page(uint8_t tab);
