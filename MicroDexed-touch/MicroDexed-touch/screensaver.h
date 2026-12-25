#ifndef _SCREENSAVER_H
#define _SCREENSAVER_H

enum ScreenSaver {
  RANDOM = 0,
  QIX = 1,
  CUBE = 2,
  SWARM = 3,
  TERRAIN = 4,
  GAMEOFLIFE = 5,
  CM5_I = 6,
  CM5_II = 7,
  BLACKSCREEN = 8,
  DISABLED = 9,
  NUM_SCREENSAVERS = 10
};

// The boot screen: the welcome animation and the progress of the loading at
// the start, in one (screensaver.cpp). begin() with the loading phases' names,
// phase() as each starts, progress() within it (0..1, a line of detail or
// nullptr), poll() from long work (keeps it animating), end() when all is
// loaded.
void boot_screen_begin(uint8_t phases, const char* const* names);
void boot_screen_phase(const char* title);
void boot_screen_title(const char* title);   // the phase's title anew
void boot_screen_progress(float fraction, const char* detail);
void boot_screen_poll(void);
void boot_screen_data(const void* p, uint32_t n);   // a piece of what is loaded (shown)
void boot_screen_end(void);
uint16_t boot_colors_get(uint8_t n, uint8_t what);
const char* boot_colors_name(uint8_t n);   // of configuration.sys.boot_colors; nullptr: no more
void InitializeCube();
void cube_screensaver();
void qix_screensaver();

// Universal OLED & LED-Ring screensaver (works with every main-screen saver)
extern bool oled_ring_screensaver_active;
  #if defined LED_RINGS
void OLED_update_screensaver_bar(void);
void oled_ring_screensaver_start(void);
void oled_ring_screensaver_stop(void);
void oled_ring_screensaver_update(void);

extern uint8_t oled_fb_owner;
// Draws the screensaver countdown bar into the current OLED framebuffer.
// Caller owns the SPI transaction and the display() call. Silently does
// nothing when the bar must not be shown.
void oled_draw_bar_row(void);

// 2.5 s master tick: rotates the OLED info mode and paints the right panel.
// Also paints the left panel when the screensaver is disabled.
void OLED_update(void);

// 1 Hz left-panel tick: info row + countdown bar. Self-throttled and
// suppressed while the screensaver is disabled or active.
void OLED_update_left_panel(void);

void oled_draw_bar_row(void);
#endif
#endif



