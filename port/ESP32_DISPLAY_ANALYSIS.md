# MDT's ESP32 display mode: worth switching to?

Analysis of 2026-10-26, MicroDexed-touch 1.9.973 (ESP firmware 1.9.966).

**Recommendation: don't switch.** The ESP32 mode mostly does what the port already does. Its useful part is a set of semantic widget calls, which can be borrowed without switching (see the last section).

## What the ESP32 display is
- **A remote display over a serial line.** With `-D ESP_DISPLAY`, `display` becomes `espdisplay` (`esp32.cpp`/`esp32.h`, about 1650 lines). Every draw call becomes a small packet on `Serial4`: sync byte `0xAA`, command, length, payload, XOR checksum (`sendPacket()`).
- **The same 320×240 layout.** Coordinates stay logical: x is 2 bytes, y a single byte. The ESP32 scales the unchanged layout up to its 800×480 panel (Waveshare 7", Elecrow 5", IPS with capacitive touch only). The layout gains nothing; it is the same upscaling the port now does natively at 480×320.
- **Bandwidth tricks:** "fast" commands skip the colour when it hasn't changed (`lastFillColor`, `lastTextFgColor`, ...), and a 16-colour palette sends 4-bit indexes (`*_INDEXED` commands).
- **Higher-level commands:**
  - `CMD_DRAW_PARAM_BAR`, `CMD_DRAW_PARAM_BAR16` and `CMD_DRAW_PANBAR`, carrying value, min, max and highlight;
  - `CMD_DRAW_PIANO_ROLL_BG_REGION` and `CMD_DRAW_PIANO_ROLL_KEYS`;
  - `CMD_SCOPE_Y_DATA`, which streams only Y values (with `CMD_SET_SCOPE_CONFIG`);
  - `CMD_GLOW_*` effects, `CMD_SCREENSAVER_START/STOP`, and `CMD_DRAW_BITMAP` (built-in bitmaps by index).
- **Input comes back from the ESP32:** `CMD_TOUCH`, `CMD_BUTTON_PRESS`, `CMD_FUNCTION_JUMP`, and `CMD_MIDI_DATA` from its BLE-MIDI and WiFi.
- **The firmware also draws some pages itself** (MIDI device selection, MIDI mapping, WiFi credentials) and serves an 800×480 screenshot web page.

## The ESP32 firmware
- **No source code.** It is in the repo only as `ESP32/*.bin`, so the renderer cannot be ported or changed, and its fonts are unknown.
- **No LVGL.** The firmware strings show no LVGL, only Arduino-ESP32 with WiFi, Preferences, NimBLE-Arduino and AsyncTCP. The graphics library may be a header-only one such as LovyanGFX, which leaves no strings. Either way, the MDT UI is not LVGL-based in any mode.

## Would moving UI refresh to another core help?
The port already does that:
- Core 0 runs the MDT UI and draws into a RAM canvas (`CILI9341Emulator`), which is just memory writes.
- Core 2 copies only the changed area to the ZynScreen over SPI (`CMDTDisplay::Update()`).

On the Teensy, ESP mode mainly avoids blocking on the SPI display. The port does not have that problem. On the Pi, ESP mode would add work on core 0 (building packets) and still leave the UI logic there.

## Cost of switching
- **57 `ESP_DISPLAY` sites in `UI.cpp`**, plus others in `touch.cpp`, `scope.cpp`, the pattern and song editors and `screensaver.cpp`. Some of them change behaviour, not only drawing, e.g. `esp_draw = false` around regions or the 150 ms sample redraw throttle.
- **A renderer to write:** the port would need its own receiver and renderer for the protocol, since the firmware is closed.
- **Input redone:** touch and buttons would go through the ESP protocol, so the existing encoder, S1–S4 and touch setup would have to be redone.

## What's worth taking from it (Phase B)
The high-level calls show where the MDT authors already pulled out widget meaning. Hooking the same spots in the ILI9341 build would let the port draw those widgets natively from their values instead of their pixels:
- `drawESPParamBar`, `drawESPParamBar16` and `drawESPPanBar`: value, min, max, highlight;
- `drawPianoRollBackgroundRegion` and `drawPianoRollKeys`;
- `drawLocalBitmap` (bitmap by index), which matches the special characters (21–24, 30, 31) that are still block-scaled.

This is a small patch in the same style as the `drawChar` hook (`patches/microdexed-touch-circle-native-text.patch`), not a switch of display mode.

## When it would make sense
Only for an external 800×480 ESP32 panel as a second display, or for BLE-MIDI. Neither applies to the ZynScreen setup.
