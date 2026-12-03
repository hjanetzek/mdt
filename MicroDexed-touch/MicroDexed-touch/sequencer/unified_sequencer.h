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
// the sequencer page on the LIVE tab in one of its views: 0 TRK, 1 MTX (the
// mute matrix), 2 PART, 3 KEYS, 4 CHORD, 5 SONG (e.g. for a controller)
void useq_open_live(uint8_t mode);
// the tab the sequencer page shows (as useq_open_page()), 0xFF: the page is
// not open; the LIVE tab's view (as useq_open_live())
uint8_t useq_page_tab(void);
uint8_t useq_live_mode(void);
