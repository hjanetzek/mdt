# Maschine Jam for MDT: plan

The goal: drive MDT's existing **AKAI APC mini** integration (`apc.cpp`) with a
**Native Instruments Maschine Jam** (`17cc:1500`), first on Circle, later as an
upstream option for the Teensy. Companion to `NI_CONTROLLERS_PLAN.md` (section 4)
and `MYKONTROL_UPSTREAM_PLAN.md`.

## 1. Summary

- **apc.cpp can be used as is.** The Jam pretends to be an **APC mini mk2**:
  its input becomes the APC's MIDI messages, and the APC's LED messages become
  Jam LED reports. `apc.cpp` and `UI.cpp` stay unchanged.
  - `midi_devices.cpp` needs three small hooks:
    - LED output from `apc()`;
    - a test that a message really comes from the APC;
    - the input injection point.
  - The Teensy needs the same hooks, so they can go upstream.
- **cabl speaks the Jam's own USB protocol**, not NI's host IPC. It talks raw
  HID to the device with hidapi or libusb, as NI's Hardware Agent would; that
  only works while NIHA is stopped. The NIHA/NIHIA IPC (the "host protocol"
  rebellion uses) exists only between NI's programs on a PC, so a bare-metal
  host doesn't need it.
- **Don't include cabl.** Use it as the protocol reference: report layout, bit
  and LED order, colour palette. It is MIT licensed, so the tables can be
  copied with attribution. The Jam driver becomes a ~300 line class in our
  Circle addon `nicontrol`, next to the M32 driver (section 4).

## 2. MDT's APC integration (what we must emulate)

Build flag `APC` (`APC == 1`: mk1, otherwise mk2). Files: `apc.{h,cpp}` and hooks
in `midi_devices.cpp`, `UI.cpp`, `MicroDexed-touch.ino`, `touch.cpp`, and the
font scroller in `ILI9341_t3n.cpp` / `esp32.cpp`.

**Input** (`handle_generic()` in `midi_devices.cpp`):
- It catches messages from any source except the Teensy's USB device port
  (`strcmp(MIDI_BY_USB, midi_device)`), on channel 1. That includes DIN MIDI
  and every USB host device.
- Note 122: Shift (held state in `apc_shift_key`).
- Notes 0–63: the 8×8 grid, note 0 bottom left, 56–63 top row.
- Notes 112–119: the 8 buttons on the right ("scene"), top to bottom. Each sits
  next to its grid row; the manual relies on this ("velocity row select" next
  to the velocity rows).
- Notes 100–107: the 8 buttons below the grid ("track"): Volume, Pan, Send,
  Device, +8, −8, −1, +1.
- CC 48–55 on channel 1: faders 1–8, absolute 0–127, used in pattern editor
  mode only. CC 56, the master fader, is unused.
- Pads are not velocity sensitive (127); releases are note-offs.

**Output:** `apc(note, colour, c)` → `midi_usb_1.sendNoteOn(note, colour, c)`.
- `colour` is an index (0–127) into the APC mk2 palette, the classic Novation
  palette: 1 `#1E1E1E`, 36 `#4CC3FF`, 40 `#4C88FF`, 78 `#00A9FF`, 124 `#B9B000`.
- MDT passes data as colours: drum note numbers for drum steps and samples,
  `song * 3 + 1` for song chains.
- `c` is the Arduino MIDI channel and means the APC's brightness or blink:
  - 1–6: brightness steps (the velocity and volume bars use them as a level
    gauge);
  - 11: blinking (the active sample);
  - 0: used by the screensaver.
- Right and bottom buttons: single colour, value 0 = off, 1 = on.
- The 8×8 text scroller (`apc_drawChar`) shows "MDT" at boot and the pattern
  number on a pattern change.

**Modes** (`APC_MODE`):
- Pattern editor: steps, velocities, active sample, volumes, faders.
- Song: shows the chains, no editing yet.
- Mute matrix.
- Switching: Shift + right buttons 1/2/3. Opening the matching MDT page also
  switches the mode.

**Upstream issues to keep in mind:**
1. `APC_MODE` changes when MDT pages open, whether or not an APC is connected.
   So with `APC` built in, **any** keyboard playing on channel 1 in the pattern
   editor is read as APC pads: an M32 on a hub, a DIN keyboard. The NoteOff
   branch doesn't even check the source or channel.
2. `apc()` always sends to `midi_usb_1`. MDT's normal MIDI out and thru also
   go to `midi_usb_1..3`, so the APC also receives played notes as LED
   commands.
3. The song page's live refresh (`UI.cpp` around line 2222) calls
   `handleNoteOn(11 / 6, pad, colour, 1)`, which plays MDT's own synths, where
   `apc(pad, colour, 11 / 6)` was presumably intended. Report it upstream; it
   doesn't concern the Jam adapter.

## 3. Maschine Jam hardware and protocol (from cabl, checked 2026-10-26)

Everything below was checked on the device with `tools/niprobe.py --dev jam`
(hidraw), unless marked otherwise.

**USB:**
- Interface 0: HID (vendor page `0xFF01`), interrupt IN `0x81` and OUT
  `0x01`, 64 byte packets, 1 ms. cabl's `0x84` is wrong; hidapi ignores it.
- Interface 1: DFU. **No MIDI interface:** the Jam's MIDI mode is made by NI's
  Hardware Agent on the PC.
- MaxPower 480 mA. On a weak laptop port the LEDs stopped updating.
- No init needed: the reports arrive and LED writes work straight away.
- Feature reports: `0xD9` = the serial number as ASCII; `0xDA`–`0xDD` look
  like strip calibration. Not needed.
- Input report `0x40` (24 bytes) is in the descriptor but was never sent.

**Input report `0x01`** (16 bytes after the ID):
- Byte 1: main encoder, the low nibble counts +1 per click to the right
  (0x0..0xF, wraps). Touch and push are button bits.
- Bytes 2..16: one bit per button, in cabl's `MaschineJam::Button` order:
  - 0 Song ("Arrange");
  - 1–8 scene buttons ("DisplayButton1..8");
  - 9 Step, 10 Pad Mode, 11 Clear, 12 Duplicate;
  - 13–16 D-pad (up, left, right, down);
  - 17 Note Repeat ("Arp");
  - 18–81 pads 1–64, pad 1 at the top left, row major;
  - 82–89 groups A–H;
  - 90 Mst, 91 Grp, 92 In, 93 Cue, 94 Browse, 95 Macro, 96 Level, 97 Aux,
    98 Control, 99 Auto, 100 Perform, 101 Variation, 102 Lock, 103 Tune,
    104 Swing;
  - 105 Shift, 106 Play, 107 Rec, 108–109 page left / right, 110 Tempo,
    111 Grid, 112 Solo, 113 Mute, 114 Select;
  - 115 encoder touch, 116 encoder push.

**Input report `0x02`** (touch strips):
- 8 × 6 bytes, strips left to right: time (u16 LE), finger 1 (u16 LE),
  finger 2 (u16 LE).
- Position 0x000..0x3FF from the bottom to the top; 0 means not touched (the
  release is a report with 0).
- Reports come about every 10 ms while a strip is touched.

**Output reports** (report ID + data):
- `0x80` buttons, 53 bytes, one brightness byte per mono LED, in cabl's
  `MaschineJam::Led` order. It includes the two 8-LED level meters
  (LevelLeft/Right 1–8, bottom to top). Brightness 0..0x7F, graded
  (0x04 still visible); 0xFF looks like 0x7F.
- `0x81` RGB pads, 80 bytes, one palette index per LED:
  - 0–7: scene buttons;
  - 8–71: pads, row major from the top left;
  - 72–79: groups A–H.
- `0x82` strips, 88 bytes: 8 strips × 11 LEDs (LED 0 at the bottom), palette
  index.
- The palette: index = hue × 4 + level, level 0..3 = dim, medium, full,
  full pale.
  - 0..3: off.
  - Hues 1–16 (red … pink) at indices 4..67.
  - 68..127: white in the same 4 levels.
  - cabl's `kJam_colors` has the RGB values for 0..71.

**Weaknesses in cabl's Jam code** (avoid them in ours):
- `processButtons` returns after the **first** changed button, so a second
  change in the same report is only noticed by a later report. Chords and
  Shift + pad can be lost.
- The colour cache in `toLedColor` is a local `std::map`, rebuilt on every
  call.
- A strip value of 0 is ignored, so releases are not reported. Finger 2 is
  not read.
- The IN endpoint constant (`0x84`) is wrong.
- `tick()` keeps its state in a function-level `static`, shared by every
  device instance.
- The embedded drivers (`MAX3421E`, `SAM3X8E`) are empty stubs.

## 4. Why not include cabl

| | cabl as a library | own driver in `addon/nicontrol` |
|---|---|---|
| fits the Circle USB stack | no: its own driver layer (hidapi, libusb, RtMidi); a Circle `DeviceHandle` would have to be written | yes: `CNIControllerDevice : CUSBHIDDevice`, the factory hook and event queue we already have |
| runtime | `std::thread`, `<chrono>`, `<mutex>`, `std::map`, `std::function`, iostream; with circle-stdlib it builds but is heavy | plain Circle C++, no heap after init |
| Teensy upstream | no: too big, needs the STL and threads | the same tables port to a USBHost_t36 driver |
| what we would use | the report layout and tables | the same, taken from cabl |
| extras (Canvas, fonts, Coordinator) | not needed: MDT draws through `apc()` | — |

So: cabl is a **reference**. Credit it in the header ("report layout and
palette from cabl, © 2015 Vincenzo Pacella, MIT").

## 5. Design

```
 Circle addon nicontrol  (reusable, no MDT knowledge)
   CNIMaschineJam : CNIControllerDevice     binds int3-0-0 of ven17cc-1500
     input:  reports 0x01 / 0x02 -> events: Button(id, on), Pad(0..63, on),
             Strip(0..7, pos 0..1023 / released), Encoder(delta), Touch
             (all changes of a report, not just the first)
     output: SetPad(index, palette), SetScene(i, palette), SetGroup(i, palette),
             SetButton(id, brightness), SetStrip(i, 11 x palette),
             SetLevel(L/R, 0..8); Update() sends only the dirty reports
             (at most ~50 Hz, synchronous like the M32, never from the IRQ)

 port/app/mdt/mdtjam.{h,cpp}  (CMDTJam, runs in the loop like CMDTNIControl)
   "APC mini mk2 emulator":
     Jam pad (row y from top, x)   -> note (7-y)*8 + x, ch 1, vel 127 / note-off
     scene 1..8                    -> notes 112..119   (APC right column, top to bottom)
     group A..H                    -> notes 100..107   (same place: below the grid)
     Shift                         -> note 122
     strip 1..8 (touched)          -> CC 48..55 = pos >> 3, ch 1
     -> circle_apc_input(type, d1, d2) -> handle_generic(1, d1, d2, "APC", type)
   LEDs: circle_apc_led(note, colour, c) from the apc() hook:
     notes 0..63    -> pad, kApcToJam[colour] (128 entries, nearest RGB),
                       level from c (1 dim, 2-3 medium, 4-6 full, 11 blink:
                       toggled by the adapter at ~2 Hz)
     notes 112..119 -> scene LED, value 0/1/2 = off / on / blink, white
     notes 100..107 -> group LED, the same, red (like the APC)
   Jam-only extras (as on the M32, through PostShortcut / virtual encoders):
     Play = start/stop, Rec, Tempo + encoder = tempo, encoder = right
     encoder (push = enter), D-pad = left encoder / back, Browse =
     the instrument page (circle_instrument_page), Song / Step / Mute =
     APC song / pattern editor / mute matrix mode (sent as Shift + scene
     1..3), strip LEDs = last fader value, level meters = master peak
```

**MDT hooks** (`#ifdef MDT_CIRCLE` for now, upstream later as a generic
"APC sink"):

1. Output, in `apc()`:
   `#ifdef MDT_CIRCLE if (circle_apc_led(a, b, c)) return; #endif`.
   It returns FALSE when no Jam is connected, so a real APC keeps working.
2. Source test: the three APC branches in `handle_generic()` test
   `apc_source(midi_device, inChannel)` instead of
   `strcmp(MIDI_BY_USB, midi_device) && inChannel == 1`.
   - Circle: true for the Jam's injected messages (`midi_device == "APC"`).
   - Upstream: true for messages from a USB host device named "APC mini". This
     uses the `usb_midi_current` / `product()` recognition from
     `MYKONTROL_UPSTREAM_PLAN.md` §2, so both plans share it.
   - This fixes upstream issue 1 for real APCs too.
3. Input: `circle_apc_input()` in `circle_ni.cpp` calls `handle_generic()` from
   the loop context. That is the same context the USB host handlers run in.

Build: the port defines `APC` (mk2 semantics, `APC=2`). Nothing changes without a
Jam (or APC) connected, apart from the welcome text on the grid.

The adapter lives next to the M32 adapter and shares its routing (the
instrument page). Both can be connected at once: the M32 plays notes, the Jam
runs the pattern editor and mute matrix.

## 6. Steps

Since 2026-10-26 the Jam support is MDT's own (`maschine_jam.cpp`, flag `MASCHINE_JAM`); the port only passes raw HID reports (`app/mdt/mdtjam.cpp`), the desktop build simulates the device (`tools/jam_sim.py`, `tests/host/jam.sim`). See `MDT_FIRST_PLAN.md` step 5. A real Jam (hidraw) and a real My Kontrol M32 (ALSA) work on the desktop build too (checked 2026-10-26).


- [x] **0. Probe (Linux, hidraw)**, `tools/niprobe.py --dev jam` (was
      `m32probe.py`). Results are in section 3.
  - Still open: the bus current with all LEDs on (480 mA declared), needed for
    the Teensy host port.
- [x] **1. Circle driver** `addon/nicontrol/nimaschinejam.{h,cpp}`, factory for
      `ven17cc-1500`. Control-port test: `jam pad <i> <colour>` and an event log.
      Commit in circle (`mdt-ni`) and refresh `patches/circle-nicontrol.patch`.
- [x] **2. Palette table** `kApcToJam[128]`. The APC mk2 RGB table comes from
      AKAI's "APC mini mk2 Communication Protocol". Map each entry to the
      nearest Jam colour, generated once by a small script in `tools/`; check
      the MDT colours (1, 2, 36, 40, 78, 124, drum notes) by eye.
- [x] **3. MDT hooks** (section 5: `apc()`, `apc_source()`, `circle_apc_input`)
      and `-DAPC=2` in the port. Without a Jam: no change (M32 on channel 1 in
      the pattern editor still plays notes).
- [x] **4. `CMDTJam`: the APC emulation.** Test against the manual (pages
      356–362):
  - pattern up/down, steps, velocity rows, active sample, ±1 / ±8, Shift +
    step clear;
  - Volume / Pan / Send / Device and Shift + arrows with the strips;
  - mute matrix, song view, mode switching;
  - boot scroller.
- [ ] **5. Jam-only extras** (section 5), strip and level feedback.
- [ ] **6. Docs:** a Jam overlay in README (which Jam button is which APC
      button), test rows.
- [ ] **7. Upstream (Teensy), after My Kontrol:**
  - a USBHost_t36 driver for `17cc:1500`, claiming the HID interface with
    interrupt in/out (like `MIDIDevice`);
  - the same hooks, and `jam.cpp` with the emulation table;
  - build flag `MASCHINE_JAM` (implies `APC`).

## 7. Open questions

- Scene buttons for the APC's right column: the APC buttons sit next to the
  grid rows; the Jam's are above the columns. Is "scene n = row n" OK, or
  should the Jam's left column (Song, Step, Pad Mode, Clear, Duplicate) take
  some of them?
- Should the Jam-only extras open MDT pages (as the M32 does), or stay inside
  the APC modes?
- Teensy: can the host port power the Jam? The APC manual already notes a
  USB Host library change for the APC's power-up.
