# My Kontrol support in MicroDexed-touch (upstream)

Goal: MicroDexed-touch (MDT) supports Native Instruments keyboards running the
open [My Kontrol](https://github.com/Gori/my-kontrol) firmware (first the
Komplete Kontrol M32), on the original Teensy 4.1 hardware and in the Circle
port, with one implementation in the MDT tree. It is contributed upstream as a
pull request to https://codeberg.org/positionhigh/MicroDexed-touch.

Today the feature lives in the Circle port (see `NI_CONTROLLERS_PLAN.md`,
section 0). This plan moves it into MDT. Circle-specific code stays only
where the platforms differ. It is step 3 of `MDT_FIRST_PLAN.md` (features in MDT, ports as hosts).

## 1. What exists now (Circle port)

| Part | Where | What it does | After the move |
|---|---|---|---|
| Protocol | `circle-stdlib/libs/circle/addon/nicontrol/mykontrol.{h,cpp}` (`CMyKontrolHost`) | handshake (HI/HELLO/IDENT), keepalive, SysEx framing, controls as events, PAGE/SLOT/VALUE/LIGHT/TRANSPORT/NOTIFY/MODES | ported to plain Arduino C++ in MDT; the Circle addon stays for other Circle projects |
| Mapping | `port/app/mdt/mdtnicontrol.{h,cpp}` | note routing (Instrument / Channel view), knobs → CCs with values on the keyboard, buttons → pages and transport, 4D → encoders, Preset ↑/↓, Browser | moves to MDT |
| MDT hooks | `MicroDexed-touch/circle_ni.cpp` (`MDT_CIRCLE`) | follow target, preset steps, instrument page, transport, page ids, redraws | merged into the MDT module (direct calls, no `extern "C"` bridge) |
| Navigation | `CMDTInput::Inject()` (emulated encoder pins of the Zynthian) | 4D and buttons as encoder turns and pushes | MDT's own virtual encoder path in `lcdml_menu_control()` |
| Transport | `CMDTUSBMIDI` packet filter (cable 1 → protocol, cable 0 → channel rewrite) | | MDT's USB host MIDI handlers (USBHost_t36), on both platforms |

## 2. Target design

```
MicroDexed-touch/
  mykontrol.h, mykontrol.cpp     #ifdef MY_KONTROL (config.h), like APC
    MyKontrolProtocol            framing, session, events, senders (no MDT knowledge)
    mykontrol_*() functions      the mapping to MDT (former mdtnicontrol + circle_ni)
  midi_devices.cpp               hooks: USB host messages of a My Kontrol device
  UI.cpp                         lcdml_menu_control(): virtual encoder input
  MicroDexed-touch.ino           mykontrol_loop() in loop()
```

### 2.1 Protocol class (`MyKontrolProtocol`)

A port of `CMyKontrolHost`, with the same behaviour:
- Types: `uint8_t`, `bool`, `millis()`; no Circle classes. Strings are `const char *`, fixed buffers.
- Input:
  - `onSysEx(const uint8_t *data, unsigned len)`: complete F0..F7 message, from the USB host SysEx handler.
  - `onChannelMessage(uint8_t status, uint8_t d1, uint8_t d2)`: channel 16 notes and CCs of the DAW cable.
- Output: a send callback `void (*send)(const uint8_t *sysex, unsigned len)`, called with complete F0..F7 messages. MDT sends them with `midi_usb_N.sendSysEx(len, data, true, 1)` (cable 1).
- `loop()`: HELLO on HI / retry every 2 s, PING every 500 ms, event queue.
- Senders: `sendModes`, `sendPage`, `sendSlot`, `sendValue`, `sendLight`, `sendTransport`, `sendNotify`, `sendText` (same fields as now).
- No dynamic allocation; RAM about 1 KB (SysEx buffer 256 bytes is enough: the keyboard's messages to the host are short; DESCRIPTION is not requested).

### 2.2 Recognising the keyboard and its cables

- **Which `midi_usb_N`:** MDT's USB host handlers don't say which device a message came from. `checkAllUSBMIDI()` (`midi_devices.cpp`, the `read()` loop) sets a global `usb_midi_current = i` before each `midi_usb_devices[i]->read()`. Handlers called from `read()` can then look up the device.
- **Is it My Kontrol:** `midi_usb_devices[i]->product()` contains "My Kontrol". Check once per connection, cache the result per device (`mykontrol_device[i]`), reset when the device disconnects (`operator bool` false).
- **Which cable:** `midi_usb_devices[i]->getCable()` inside the handler: 0 = Keys, 1 = DAW.
- **Handlers:** the USB host handlers are registered for `midi_usb_1` (17 handlers) and `midi_usb_2` (7). The keyboard can be any of the three. Register at least NoteOn, NoteOff, ControlChange, PitchChange, AfterTouch, AfterTouchPoly and SystemExclusive for all three, with the same functions as `midi_usb_1`.

### 2.3 Hooks in `midi_devices.cpp`

At the top of the USB host handlers (before soft MIDI thru and `handle_generic`):

```cpp
#ifdef MY_KONTROL
void handleNoteOn_MIDI_DEVICE_USB_HOST(byte ch, byte note, byte vel)
{
  if (mykontrol_filter(midi::NoteOn, &ch, note, vel))   // false: consumed (DAW cable)
    handle_generic(ch, note, vel, MIDI_BY_USB_HOST, midi::NoteOn);
}
#endif
```

- `mykontrol_filter()`:
  - Not from a My Kontrol device: returns true, nothing changes.
  - DAW cable: feeds the protocol and returns false.
  - Keys cable: rewrites `*ch` to the routed channel. A note-off goes to the channel of its note-on (table per note), as now.
- SysEx: `handleSystemExclusive_MIDI_DEVICE_USB_HOST()` passes DAW-cable SysEx to the protocol and returns. MDT's own SysEx handling (Dexed voice dumps) does not see it.
- Knob CCs are generated by the module and go to `handle_generic(..., midi::ControlChange)` directly (today: `CMDTUSBMIDI::InjectPacket`).

### 2.4 Navigation in `UI.cpp`

Like the RA panel (`ra_panel_enc_l/r`, `ra_panel_btn_l/r` in `lcdml_menu_control()`):

```cpp
#ifdef MY_KONTROL
  if (mykontrol_enc_l) { g_LCDML_CONTROL_Encoder_position[ENC_L] = 4 * mykontrol_enc_l; mykontrol_enc_l = 0; }
  if (mykontrol_enc_r) { g_LCDML_CONTROL_Encoder_position[ENC_R] = 4 * mykontrol_enc_r; mykontrol_enc_r = 0; }
  if (mykontrol_btn_l) { LCDML.BT_quit();  encoderDir[ENC_L].ButtonShort(true); mykontrol_btn_l = false; }
  if (mykontrol_btn_r) { LCDML.BT_enter(); encoderDir[ENC_R].ButtonShort(true); mykontrol_btn_r = false; }
#endif
```

- **Signs:** the RA panel negates the right encoder. Check the directions on the Teensy; the Circle port's directions (4D up = left encoder +1, turn = right encoder) are the reference for how it should feel.
- **One step per call:** `g_LCDML_CONTROL_Encoder_position` takes one step per pass. Fast 4D turns accumulate in `mykontrol_enc_*` and are spent one detent per pass, or all at once if MDT's encoder code accepts multiples of 4 (to check).
- **Page jumps** (S1–S4 equivalents, arpeggiator, mixer, live sequencer, mute matrix, instrument page): the module sets a pending jump (`mykontrol_jump`: a function pointer, or "root"), and `lcdml_menu_control()` performs it, next to the virtual encoders. The Circle port's shortcut hook (`circle_take_shortcut`) works the same way.

### 2.5 Mapping (unchanged behaviour)

| Control | Action |
|---|---|
| Views (M / S, Plug-in) | Instrument (5): keys and knobs follow the instrument of the current page. Channel (16): fixed channel |
| Knobs 1–8 | CC 7, 10, 91, 93, 107, 104, 103, 1 on the routed channel; names and values on the keyboard |
| Preset ↑ / ↓ | Instrument view: preset of the instrument whose page was shown last. Dexed voice, braids preset (`/BRAIDS`); microsynth, epiano and drum kit from the performances (MIDI channel kept). Channel view: the channel |
| Browser | the page of the instrument on the routed channel (again: the next one on it); redraws an open page |
| 4D | turn = right encoder (Shift: left), push / right = right push, left = back, up / down = left encoder |
| Undo, Loop, Quantize | main menu, pattern editor, song |
| Ideas, Metro, Rec, Shift + M | live sequencer, mixer, arpeggiator, mute matrix |
| Play / Stop | sequencer start/stop, stop |
| Lights, transport | used buttons dim, Play/Rec state, tempo |

The S1–S4 shortcuts of the Circle port (`circle_take_shortcut`) are board specific. The module calls MDT's page functions instead: main menu = `LCDML.MENU_goRoot()` (as S1 does), voice select, pattern editor, song.

### 2.6 Configuration

- Build flag `MY_KONTROL` in `config.h` (default on, like `MIDI_DEVICE_USB_HOST`? To discuss upstream).
- Later, optional: a system menu entry "My Kontrol: on/off" and the Channel view's channel in the configuration.

## 3. Circle port after the move

- `addon/arduino` shim: implement `MIDIDeviceBase::product()` (and `manufacturer()`): `CMDTUSBMIDI` copies Circle's device properties into the MIDIDevice object on connect. `getCable()` and SysEx already work (Teensy's MIDIDeviceBase parser).
- Remove `app/mdt/mdtnicontrol.{h,cpp}` and `circle_ni.cpp` (MDT tree), the packet filter and `InjectPacket` in `CMDTUSBMIDI` if nothing else uses them, `CMDTInput::PostShortcut` if unused.
- Build with `-DMY_KONTROL` (or via config.h).
- Keep `CMyKontrolHost` in the Circle addon (other Circle projects) and the crash safe mode.

## 4. Steps

Steps 1–7 done 2026-10-26 (`MDT_FIRST_PLAN.md` step 3). Differences from the design above: the protocol class is `mykontrol_protocol.{h,cpp}` (`MyKontrolProtocol`), the mapping `mykontrol.{h,cpp}`; navigation goes through MDT's generic `virtual_input.{h,cpp}` (turns into the encoder positions, pushes through the hardware button's edge detection), not RA-panel style flags; knob CCs go through the USB host CC handler; the step 1 unit test is the desktop `.sim` tests (`tests/host/mykontrol.sim`, `navigation.sim`) instead of byte comparisons.


1. [x] `mykontrol.{h,cpp}` in MDT: the protocol class (port of `CMyKontrolHost`) with a host-side unit test on the PC: feed recorded HI/IDENT/control messages, check the generated HELLO/PAGE/VALUE bytes against the Circle version's output.
2. [x] Device and cable recognition (`usb_midi_current`, `product()`, `getCable()`), handlers for all three `midi_usb_N`.
3. [x] `mykontrol_filter()` and the SysEx hook in `midi_devices.cpp`.
4. [x] Mapping: move `mdtnicontrol.cpp` and `circle_ni.cpp` into the module; knob CCs via `handle_generic`.
5. [x] Virtual encoders and page jumps in `UI.cpp` / `mykontrol_loop()`.
6. [x] Circle port: shim `product()`, remove the old adapter, build with `MY_KONTROL`, test on the Pi (section 5). Commit.
7. [x] Teensy build: PlatformIO (`pip install platformio`), `env:psram-*`, with and without `MY_KONTROL`; check RAM/flash (`tools/teensy-build.sh`, numbers in `MDT_FIRST_PLAN.md` step 3).
8. [ ] Teensy test on a real MDT (section 5).
9. [ ] Upstream: ask the maintainers (Codeberg issue) whether they want it and how (flag default, menu option). Then a PR with only the generic parts: `mykontrol.*`, the hooks, config flag, a short doc (wiring nothing: USB host port; firmware link; button table). Keep `MDT_CIRCLE` patches out of it.

## 5. Tests (both platforms)

| Test | Pass |
|---|---|
| Plug in (and replug) the M32 with My Kontrol | "Connected" on the keyboard, page with instrument name and 8 knob names |
| Keys in the Instrument view on voice select / microsynth / braids / epiano / drums | the instrument of the page plays; note-offs stay correct while switching pages with held keys |
| Channel view, Preset ↑/↓, keys | channel shown on the keyboard, keys play on it |
| Knobs | values change on the keyboard and in the sound; endless, no jumps |
| Preset ↑/↓ for each instrument | new preset sounds, popup with name, MDT page updates |
| Browser, also on an open page and on a channel with two instruments | right page and instance |
| 4D, buttons | navigation and pages as in the table; Play/Rec lights follow the sequencer |
| Other USB MIDI devices at the same time (e.g. a plain keyboard) | unaffected: no channel rewriting, no protocol |
| Dexed SysEx voice dump from a computer | still works (not taken by the module) |
| Without the keyboard | MDT unchanged, no extra CPU load worth mentioning |
| Teensy only: RAM / flash use, USB host stability over an hour of playing | within limits, no hangs |

### Desktop tests (Linux host build)

`tools/mykontrol_sim.py` simulates the keyboard (device side of the protocol) as a virtual USB MIDI device of `host/build/mdt`; `tests/host/mykontrol.sim` is a regression test of the mapping (`tests/host/run.sh`). Use it for each step above before the Pi or Teensy test, and extend the `.sim` tests with the table rows that can be checked from the keyboard side (page, values, lights, transport, popups).

## 6. Open questions

- Is upstream interested, and should it be on by default?
- 4D directions and encoder step sizes on the Teensy (RA panel precedent negates the right encoder).
- Default MIDI channels: MDT defaults instruments to omni, which makes the Channel view and Browser less useful. Suggest distinct default channels, or document it.
- Second device: My Kontrol on other NI keyboards (S MK2/MK3 once ported) works with the same code if they report the same protocol; the M32's single display line set is the only screen assumption.
