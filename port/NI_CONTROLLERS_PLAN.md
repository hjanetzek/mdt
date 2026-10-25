# Native Instruments controllers for MDT on Circle

Goal: use NI controllers with MicroDexed-touch (MDT) on the Zynthian, beyond plain
MIDI keys. Order: **Komplete Kontrol M32** first, then **Maschine Jam**, then
**Maschine MK2**.

The device side (USB/HID protocol, LEDs, displays) goes into a reusable Circle
addon. The MDT side (what a button does) stays in the port.

## 1. What the reference projects give us

| project | what it is | useful for us |
|---|---|---|
| `ni-usb/flin-m32` | FL Studio script (Python) for the M32 | the **NIHIA "DAW" MIDI protocol** (CCs on ch 16: play=16, rec=18, stop=20, loop=22, metro=23, tempo=24, undo=32, quantize=34, mute=67, solo=68, 4D encoder 48/50/52/96). NIHIA on the host makes this protocol from the HID reports, and there is no NIHIA on bare metal. So this is only a **list of controls and a model for the semantics**, not a wire format. |
| `ni-usb/rebellion` | talks to NIHA/NIHIA over their IPC (Win/macOS), Lua scripts | **USB product IDs** (`scripts/mappings.lua`): M32 = KOMPLETE_KONTROL_M `17cc:1860`, Maschine Jam `17cc:1500`, Maschine MK2 `17cc:1140`, KK S‑MK2 `17cc:1610/1620/1630`, plus control names and indices per device. These are IPC indices, not HID bit positions, but they help name things. Not usable directly: it needs the NI services. |
| `ni-usb/qKontrol` | Qt app, **raw USB** (hidapi + libusb) for Komplete Kontrol S‑MK2 | the only **direct USB** reference. HID input report `0x01` (buttons as a bit field, bytes 1..), report `0xaa` (51 bytes, knob values at 17+2i), LED output report (`lightArray`, one brightness byte per button), and display images over a bulk endpoint (interface 3, EP 3). The README says the M32/A‑series is **different hardware**, so the layout does not carry over, but the method does. |

| `ni-usb/free-m32` | Haskell + C++ experiment (hidapi, `17cc:1860`), turns M32 buttons into key presses | the **M32 HID input report, stock firmware** (details below). It reads reports with no init message, so the stock firmware sends them without NIHIA. |
| `ni-usb/m32duino` | Arduino board package: **replacement firmware** for the M32 (STM32F103), flashed through NI's DFU bootloader. The stock firmware can be restored. | **Hardware facts:** 21 LED buttons (names and order in `m32_pinmap.h`), SSD1306 128×32 OLED, 8 endless sin/cos encoders with capacitive touch, a "joycoder" (rotary, 4-way, click), 2 multi-touch strips. Also an **option B** (section 2.1). It does not document the stock HID protocol. |

Conclusion: the **input side of the M32 is mostly known** (free-m32). The
**output side** (LEDs and OLED through the stock firmware's HID) and the
knob/strip bytes are not documented anywhere. We capture those in Phase 0, which
is easy on the Pi because syslog and the control port are already there.

### M32 HID input report (from free-m32, stock firmware)

Report ID 1. Byte 0 is the ID; offsets below count from byte 1 (as in free-m32's `drop 1`).

| bytes | content |
|---|---|
| 0–4, bit n (LSB first) = control n | 00 shift, 01 scale, 02 arp, 03 undo, 04 quantize, 05 ideas, 06 loop, 07 metro, 08 tempo, 09 play, 0a rec, 0b stop, 0c preset ▲, 0d preset ▼, 0e ◀ (M), 0f ▶ (S), 10 browser, 11 plug-in, 12 track, 13 octave −, 14 octave +, 15–18 unknown (likely the joycoder's 4 directions), 19–20 knob 1–8 touch, 21 joycoder click, 22–27 unknown |
| 5–22 | not decoded; probably the 8 knob positions (16 bit each) |
| 23, low nibble | joycoder rotation, 4-bit absolute counter (wraps; difference → delta) |
| 24–35 | not decoded (touch strips?) |
| 36 | lowest key note: **the firmware applies Octave ± itself** |

Shift is a plain bit. The "Shift + X" functions (Edit, Redo, Auto, Restart,
Count-in, Clear, MIDI, Instance, Fixed velocity, Key mode) are up to the host,
so we can assign them freely.

### What the Pi sees today (pi.log)

```
Device ven17cc-1860 (FS)  "Native Instruments KOMPLETE KONTROL M32"
  int1-1-0   audio control        -> Circle USB MIDI (used)
  int1-3-0   MIDI streaming       -> umidi1, keys play (works)
  int3-0-0   HID                  -> "Function is not supported"  <- buttons, knobs, LEDs, OLED
  intfe-1-1  DFU                  -> ignore
```

Keys, and possibly the touch strips, arrive as USB MIDI already. Everything
else is on the HID interface, which nothing claims yet.

## 2. Architecture

```
 Circle addon  addon/nicontrol/            (reusable, no MDT knowledge)
 ├─ CNIControllerDevice : CUSBHIDDevice    binds the HID interface of ven17cc-*
 │    ReportHandler -> decode -> TNIEvent queue (IRQ safe)
 │    SetLED / SetLEDs / WriteDisplay       (output reports, async)
 │    device registry "nictl1", "nictl2"... (like umidi1)
 ├─ CNIKompleteKontrolM32  report layout, control table, OLED 128x32
 ├─ CNIMaschineJam         8x8 RGB pads, 8 touch strips, buttons
 └─ CNIMaschineMK2 / CNIKompleteKontrolMK2   (later)

 Circle (small patch, upstream candidate)
   usbdevicefactory.cpp: in the int3-0-0 branch, vendor ven17cc-* -> CNIControllerDevice::Create()
   (same pattern as the existing Apple keyboard exception). Better: a tiny generic
   hook "RegisterHIDVendorDriver(vendor, factory)" so addons don't need core edits.

 port/app/mdt/mdtnicontrol.{h,cpp}         (MDT adapter, runs in the main loop)
   events -> MDT actions (inject encoders/buttons, transport, page jumps)
   note routing (channel / follow mode), LED and OLED feedback

 MDT tree (patch like the UI.cpp shortcut hook)
   circle_follow_target_channel(): instrument shown on the current page -> MIDI channel
```

Design points:

- **Device-neutral events.** `TNIEvent { nDevice, Type (Button, Knob, Encoder4D, Pad, Strip, Touch), nControl (per-device enum, e.g. M32_PLAY), nValue / nDelta }`. Apps register a handler or poll `GetEvent()`. Absolute knob values become deltas in the driver because NI knobs are endless.
- **The MIDI interface stays Circle's.** The M32's keys keep coming through `umidiN`. `mdtusbmidi` learns which `umidiN` belongs to which `nictlN` (the same parent `CUSBDevice`) so it can re-route that keyboard's notes (section 3.1).
- **Threading.** Reports complete in the USB IRQ on core 0. The driver only copies them into a ring buffer. Decoding and dispatch happen in `Process()` from MDT's loop, next to `m_USBMIDI.Process()`. Output reports are sent async from the same context, never from `ReportHandler()` (a Circle restriction).
- **Data-driven layouts.** Each device class is mostly a table: report ID, byte, bit mask → control, plus LED index → output byte. Phase 0 tooling generates these tables.

### 2.1 Option B: our own M32 firmware (m32duino)

Instead of the stock firmware's HID, we could flash an m32duino firmware that
presents the M32 as a **class-compliant USB MIDI device**:
- buttons, knobs and touch as CC/NRPN;
- LEDs and OLED driven by SysEx;
- touch strips as pitch bend / CC.

Then Circle needs no new USB driver at all, and any MIDI host can use the M32
fully.

Costs:
- every user has to reflash (using m32duino's forced-DFU key combination; reversible);
- we would maintain an STM32 firmware;
- key velocity scanning has to be as good as NI's.

**Recommendation:** go with the stock firmware and an HID driver (option A, this
plan). It works out of the box, and the input side is already known. Keep option
B for features the stock firmware can't do (e.g. if its OLED can't be driven
through HID).

## 3. M32 → MDT mapping (proposal)

M32 hardware (m32duino, free-m32):
- 32 keys;
- 8 endless knobs with touch sensing;
- the joycoder: rotary, 4 directions, click;
- pitch and mod touch strips;
- a 128×32 mono OLED;
- 21 LED buttons: Shift, Scale/Edit, Arp/Edit, Undo/Redo, Quantize/Auto, Ideas, Loop, Metro, Tempo, Preset ▲, Preset ▼, Play/Restart, Rec/Count-in, Stop/Clear, ◀/M, ▶/S, Track/Instance, Plug-in/MIDI, Browser, Octave −, Octave +.

### 3.1 Note routing: the first milestone

Two modes, toggled with **Plug-in / MIDI** (labels match their meaning, and the LEDs show the mode):

| mode | button | the keys play on |
|---|---|---|
| **Follow** (default) | Plug-in lit | the instrument **currently being edited**, see below |
| **Channel** | MIDI lit | a fixed MIDI channel 1–16 (setting, saved) |

- **Follow target.** MDT already maps the current page to an instrument for its on-screen keyboard (`virtual_keyboard_smart_preselect_mode()`, VK_* → channel in `virtualkeyboard.cpp` ~l.415). A new MDT function `circle_follow_target_channel()` reuses that mapping without touching the VK display state:
  - voice select → the selected Dexed instance
  - microsynth → that instance
  - braids, epiano, granular, CV
  - pattern editor → drums or the pattern's instrument
  - live sequencer → the selected track's instrument
  - anything else → the last target.
  The incoming channel byte is rewritten in `mdtusbmidi` before the event reaches MDT's MIDI queue, so `handleNoteOn` and the sequencer recording see an ordinary channel.
- **◀ / ▶ step the target.** In Channel mode they step the channel; in Follow mode they move to the previous or next instrument and jump to its page, so the target is always what is on screen. **Track** + joycoder turn selects directly. The OLED shows `CH 3` or `DX2`, and the MDT screen shows a short toast.
- **No hanging notes.** The driver remembers the output channel for each held key. A note-off goes to the channel its note-on used, even after the mode or page changes.
- **Octave −/+** is applied **by the M32 firmware** (report byte 36 is the lowest key), so the notes arrive transposed already. We only mirror the offset on the OLED. Phase 0 checks whether Shift + Octave also transposes; if not, Shift + Octave is free.
- **Strips.** Pitch → pitch bend and mod → CC1, both on the routed channel. They may already arrive as MIDI; if they come as HID, the driver converts them.

### 3.2 Navigation (MDT's two encoders)

| M32 | MDT |
|---|---|
| joycoder turn | right encoder turn (value / list) |
| joycoder click | right encoder push (select) |
| joycoder left / right | left encoder turn (menu up/down, page) |
| joycoder up / down | right encoder turn ×10 (fast scroll) |
| Shift + joycoder click | left encoder push (back) |

Implemented through the existing injection in `mdtinput` (the same path as `inject enc/push`), so MDT needs no change.

### 3.3 Buttons

| M32 | MDT | Shift + |
|---|---|---|
| Play | sequencer start/stop (`handleStart`/`handleStop`) | restart |
| Rec | step/live record arm (`seq.step_recording` on the pattern editor, live sequencer record) | count-in toggle |
| Stop | stop | panic: all notes off |
| Loop | song page loop / pattern loop | – |
| Metro | metronome (if available; else unused) | – |
| Tempo | tap tempo → `seq.bpm` | – |
| Browser | voice select (= S2) | – |
| Scale | pattern editor (= S3) | – |
| Arp | arpeggiator page | – |
| Track | mixer / multi-band page | Instance: switch the follow target to the next instrument |
| Undo | main menu (= S1, "home") | – |
| Quantize | song (= S4) | – |
| Preset ▲ / ▼ | previous / next voice (preset) of the target instrument: Dexed voice, microsynth or braids preset, drum kit | previous / next bank |
| ◀ / ▶ (printed M / S; in NI's software they page the knob mapping) | previous / next target (3.1); once there are knob maps (3.4), knob page instead and Track + ◀/▶ for the target | M / S: mute / solo the target's sequencer track |
| Ideas | live sequencer | mute matrix |

Page jumps use the existing `circle_take_shortcut` / `OTHER_jumpToID` hook, so the button table is just data (`mdtnicontrol.cpp`).

### 3.4 Knobs and display (after the first milestone)

- **Phase 1.** The 8 knobs send CCs on the routed channel: 7 volume, 10 pan, 91 reverb, 93 chorus, 94 delay, 74 cutoff, 71 resonance, 1 mod. MDT already reacts to these, so the knobs work at once on every instrument.
- **Phase 2.** Page-aware knob maps: a table `{LCDML page → 8 × (name, getter/setter or editableValue)}`. MDT's `editableValue` objects make this natural for newer pages. Touching a knob shows its name and value on the OLED, and turning it changes it.
- **OLED.** One line for the mode and target (`FOLLOW DX2` / `CH 3`), one for the last touched parameter.
- **LEDs.**
  - Play blinks with the sequencer.
  - Rec is lit while armed.
  - Plug-in/MIDI shows the mode.
  - Buttons without a function are dark.

## 4. Later devices (shape only)

- **Maschine Jam.**
  - The 8×8 RGB pads plus scene/group buttons are the APC Mini use case. MDT already has `apc.cpp` (pattern step entry, mute matrix, song chains, volume pads), so Jam can feed the same functions. The `apc_*` entry points would be split from the APC MIDI encoding.
  - The 8 touch strips act as faders, like APC CC 48–56.
  - No keys and probably no MIDI class interface, so everything is HID.
- **Maschine MK2** (`17cc:1140`):
  - 16 pressure-sensitive RGB pads, read from the HID pressure values: drums and the pattern editor's step entry;
  - 8 knobs, a master encoder, 2 × 128×64 mono displays and many buttons (group A–H, transport, pad modes);
  - the displays could show the knob names, like the M32's OLED.
  - It also has MIDI in/out jacks, which could become an extra MIDI port for MDT.
  - Its protocol is not in the checked-out projects (rebellion only has its IPC indices), so it gets the same Phase 0 capture.

## 5. Phases

0. **Probe (protocol capture).**
   - `CNIControllerDevice` in "raw" mode: log the HID report descriptor, stream every input report over a new control-port command `nihid` (UDP), and accept raw output reports (`nihid out <hex>`) to find the LED and OLED formats.
   - `tools/nicapture.py` prompts "press PLAY", "turn knob 3 right", ... and records the changed bits and bytes, then writes the device table (C++). The same for LEDs: it walks the output bytes and asks which lights up.
   - For the M32 the input layout is known (free-m32). Phase 0 only has to decode the knob and strip bytes, the joycoder directions (bits 15–18?) and the **output reports**: LEDs and OLED. Pairing input bits with m32duino's LED order should make the LED report easy to find.
   - Also check whether the strips arrive as MIDI or HID, and whether the MIDI interface has a second cable.
1. **M32 input.**
   - Addon with decoded events.
   - MDT adapter: Follow/Channel routing, navigation, buttons.
   - Control-port `inject ni <control> <value>` and a test row in README.
2. **M32 feedback.** LEDs and OLED.
3. **Knob maps** (Phase 2 of 3.4).
4. **Maschine Jam** (APC path refactor), then **MK2**.

Each phase ends with a commit in all touched repos. The Circle patch is kept as a separate commit for upstreaming.

## 6. Open questions

- Default mode **Follow**, and Plug-in/MIDI as the toggle: OK?
- Should the Channel-mode channel and the routing mode be saved in MDT's configuration (SD), or stay volatile?
