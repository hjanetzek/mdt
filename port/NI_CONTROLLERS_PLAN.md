# Native Instruments controllers for MDT on Circle

Goal: use NI controllers with MicroDexed-touch (MDT) on the Zynthian, beyond plain
MIDI keys. Order: **Komplete Kontrol M32** first, then **Maschine Jam**, then
**MK2** (open question below: Maschine MK2 or Komplete Kontrol S‑MK2).

The device side (USB/HID protocol, LEDs, displays) goes into a reusable Circle
addon. The MDT side (what a button does) stays in the port.

## 1. What the reference projects give us

| project | what it is | useful for us |
|---|---|---|
| `ni-usb/flin-m32` | FL Studio script (Python) for the M32 | the **NIHIA "DAW" MIDI protocol** (CCs on ch 16: play=16, rec=18, stop=20, loop=22, metro=23, tempo=24, undo=32, quantize=34, mute=67, solo=68, 4D encoder 48/50/52/96). NIHIA on the host makes this protocol from the HID reports, and there is no NIHIA on bare metal. So this is only a **list of controls and a model for the semantics**, not a wire format. |
| `ni-usb/rebellion` | talks to NIHA/NIHIA over their IPC (Win/macOS), Lua scripts | **USB product IDs** (`scripts/mappings.lua`): M32 = KOMPLETE_KONTROL_M `17cc:1860`, Maschine Jam `17cc:1500`, Maschine MK2 `17cc:1140`, KK S‑MK2 `17cc:1610/1620/1630`, plus control names and indices per device. These are IPC indices, not HID bit positions, but they help name things. Not usable directly: it needs the NI services. |
| `ni-usb/qKontrol` | Qt app, **raw USB** (hidapi + libusb) for Komplete Kontrol S‑MK2 | the only **direct USB** reference. HID input report `0x01` (buttons as a bit field, bytes 1..), report `0xaa` (51 bytes, knob values at 17+2i), LED output report (`lightArray`, one brightness byte per button), and display images over a bulk endpoint (interface 3, EP 3). The README says the M32/A‑series is **different hardware**, so the layout does not carry over, but the method does. |

Conclusion: **no project documents the M32's raw HID protocol.** We have to capture it ourselves (Phase 0). The Pi makes this easy because we already have syslog and the control port.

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

## 3. M32 → MDT mapping (proposal)

M32 hardware: 32 keys, 8 endless touch-sensitive knobs, 4D push encoder (turn, push, up/down/left/right), pitch and mod touch strips, 128×32 mono OLED, white LED buttons: Shift, Scale, Arp, Undo/Redo, Quantize/Auto, Ideas, Loop, Metro, Tempo, Play/Restart, Rec/Count-in, Stop/Clear, Track/Instance, Plug-in/MIDI, Browser, Octave −/+, Mute, Solo. *The list of controls is verified in Phase 0.*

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
- **Channel select.** In Channel mode: **Shift + Octave −/+** steps the channel. **Track** + 4D turn selects it directly. The OLED shows `CH 3`, and the MDT screen shows a short toast.
- **No hanging notes.** The driver remembers the output channel for each held key. A note-off goes to the channel its note-on used, even after the mode or page changes.
- **Octave −/+** transposes in steps of 12. The LED brightness shows the offset. **Shift + Octave** is the channel step (above).
- **Strips.** Pitch → pitch bend and mod → CC1, both on the routed channel. They may already arrive as MIDI; if they come as HID, the driver converts them.

### 3.2 Navigation (MDT's two encoders)

| M32 | MDT |
|---|---|
| 4D turn | right encoder turn (value / list) |
| 4D push | right encoder push (select) |
| 4D left / right | left encoder turn (menu up/down, page) |
| 4D up / down | right encoder turn ×10 (fast scroll) |
| Shift + 4D push | left encoder push (back) |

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
| Mute / Solo | mute matrix (the current instrument's track) | – |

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
- **Maschine MK2.** 16 velocity pads (drums, via HID pressure values), 8 knobs, 2×128×64 displays, 4 encoders and many buttons.
- **Komplete Kontrol S‑MK2.** Keys over MIDI, the same knob/button layout family as the M32, two 480×272 colour displays over bulk (qKontrol shows how). It could mirror MDT pages or show parameters.

## 5. Phases

0. **Probe (protocol capture).**
   - `CNIControllerDevice` in "raw" mode: log the HID report descriptor, stream every input report over a new control-port command `nihid` (UDP), and accept raw output reports (`nihid out <hex>`) to find the LED and OLED formats.
   - `tools/nicapture.py` prompts "press PLAY", "turn knob 3 right", ... and records the changed bits and bytes, then writes the device table (C++). The same for LEDs: it walks the output bytes and asks which lights up.
   - Also check whether the M32 needs an init or "host mode" message before it sends button reports or accepts LEDs. The MIDI interface's cable count may reveal a second (DAW) port.
1. **M32 input.**
   - Addon with decoded events.
   - MDT adapter: Follow/Channel routing, navigation, buttons.
   - Control-port `inject ni <control> <value>` and a test row in README.
2. **M32 feedback.** LEDs and OLED.
3. **Knob maps** (Phase 2 of 3.4).
4. **Maschine Jam** (APC path refactor), then **MK2**.

Each phase ends with a commit in all touched repos. The Circle patch is kept as a separate commit for upstreaming.

## 6. Open questions

- **"MK2"**: Maschine MK2 (`17cc:1140`, pads) or Komplete Kontrol S‑MK2 (`17cc:16x0`, keys and colour displays)?
- Default mode **Follow**, and Plug-in/MIDI as the toggle: OK?
- Should the Channel-mode channel and the routing mode be saved in MDT's configuration (SD), or stay volatile?
