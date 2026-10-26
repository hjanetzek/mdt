# Features in MicroDexed-touch, ports as hosts: plan

Goal: all feature development happens in the MicroDexed-touch tree (submodule `../MicroDexed-touch`, branch `circle-port`), as plain Arduino C++ that also builds and runs on the Teensy 4.1. The Circle port (`app/`, `hal/`, `addon/`) and the Linux build (`host/`) only provide the platform: the Teensy APIs MDT already uses, board drivers and test tooling. A feature written once works on Teensy, Pi and desktop, and the desktop build becomes the fast loop for developing it.

Today most controller work (My Kontrol, Maschine Jam) lives on the port side, with MDT reached through `extern "C"` bridges (`circle_ni.cpp`). This plan moves it and sets the rules for new work.

## 1. Rules

1. **Feature or platform?** If an MDT on the Teensy would need the code to have the feature, it belongs in MDT. The port only implements what the Teensy gets from its core and libraries (Arduino core, USBHost_t36, ILI9341_t3n, SD, Audio) and what is specific to the board (Zynthian encoders and buttons, the ZynScreen, the PCM5242).
2. **Feature code in MDT** uses only APIs that exist on the Teensy. No Circle types, no `MDT_CIRCLE` or `MDT_HOST`. Optional features get a flag in `config.h`, like `APC` (`MY_KONTROL`, `MASCHINE_JAM`).
3. **`MDT_CIRCLE` in MDT** marks only port hooks of the renderer and the platform: native drawing in `ILI9341_t3n`, touch, system tests, the zeroed heap assumptions. `MDT_HOST` never appears in MDT; the two ports differ only below the Teensy API.
4. **Bug fixes found by the port** (64-bit addresses, undefined behaviour, out-of-bounds reads) are unconditional, with no `#ifdef`, and are upstream candidates.
5. **No patch files.** Each repository is a submodule on its own branch; `git log` and `git format-patch` give the patches when needed, e.g. `git -C ../MicroDexed-touch format-patch 3d5ea43c..circle-port -- MicroDexed-touch/mykontrol.cpp`. Commits stay split by kind (bug fix / port hook / feature), so an upstream PR is a cherry-pick.
6. **Every MDT change compiles for the Teensy** (PlatformIO, step 1) before it is committed, with the feature flags on and off.

## 2. The boundary: what the ports provide

| Teensy API used by MDT | Circle port | Linux build | Missing for the move |
|---|---|---|---|
| Arduino core, `millis()`, `Serial`, `EEPROM` | `addon/arduino` | same, `host/` shims | |
| Audio library (`AudioStream`, I2S out) | `addon/teensyaudio`, I2S DMA | SDL2 audio or null output | |
| `ILI9341_t3n` drawing, `XPT2046` touch | `ili9341emu`, native hooks; ZynScreen touch | SDL window; mouse = touch | |
| SD (`SD.h`, FatFs) | SD card | FatFs on a card image | |
| USBHost_t36 `MIDIDevice` (`midi_usb_1..3`) | `CMDTUSBMIDI` on Circle's USB MIDI | `hostmidi`: ALSA clients, virtual devices | `product()`, `manufacturer()`; handlers for all three devices (MDT side) |
| USBHost_t36 HID (`USBHIDInput`, raw reports) | — (today: `CNIMaschineJam` decodes in the Circle addon) | — | a raw HID device: input reports in, output reports out (step 5) |
| Board encoders and buttons | `mdtinput`, `zynmcp` (MCP23017) | `hostboard` (virtual MCP23017), keys | |

Stays on the port side, as test tooling, not features: the control port (`inject`, `screenshot`, `mdtstats`, `vmidi`, ...), `tools/uiwalk.py`, `tools/mykontrol_sim.py`, `tests/host/`, the crash safe mode, netboot and SD install.

## 3. What moves

| Today (port side) | Lines | After |
|---|---|---|
| `addon/nicontrol/mykontrol.{h,cpp}` in Circle (`CMyKontrolHost`): protocol, handshake, keepalive | 600 | MDT `mykontrol.{h,cpp}`, protocol class (plain C++), plus `BYE` on shutdown |
| `app/mdt/mdtnicontrol.{h,cpp}`: mapping (note routing, knobs, buttons, 4D, presets, Browser) | 560 | MDT `mykontrol.cpp`, mapping part |
| MDT `circle_ni.cpp`: `circle_*` bridges (target, presets, transport, pages, APC hooks) | 490 | merged into the modules as direct calls; the file disappears |
| `app/mdt/mdtjam.{h,cpp}`: Jam as APC mini mk2 (pads, scenes, strips as faders, palette, blink) | 500 | MDT `maschine_jam.{h,cpp}`, next to `apc.cpp` |
| Circle `addon/nicontrol/nimaschinejam.cpp`: Jam report decoding and LED reports | 380 | MDT `maschine_jam.cpp`; the port gives raw reports only |
| `CMDTUSBMIDI` packet filter and `InjectPacket`, `CMDTInput::PostShortcut` | | removed once unused; MDT's USB host handlers see the controller directly |
| Zynthian S1–S4 shortcuts (`circle_take_shortcut` in `UI.cpp`) | | MDT gets a generic page jump (`ui_jump()`, used by My Kontrol, the Jam and the shortcuts); the board code only reports the button |
| Circle `addon/nicontrol/nikkm32.cpp` (M32 HID, NI stock firmware) | | not used by MDT; dropped from the MDT build, kept on the `mdt-ni` branch |

After the move `app/mdt/` holds only the kernel, display, touch, input, USB MIDI and HID transports; `circle_ni.cpp` is gone; and the `MDT_CIRCLE` hooks in MDT are the renderer and platform hooks of rule 3.

## 4. Development loop (new features)

1. Edit MDT (feature code) → `cmake --build host/build` (seconds) → `tests/host/run.sh`, or the window together with a simulator (`tools/mykontrol_sim.py`; for HID devices a `vhid` counterpart of `vmidi`, step 5).
2. Teensy compile check (step 1).
3. Pi with the real controller (`tools/deploy.sh`).
4. Teensy with the real controller, before an upstream PR.

## 5. Steps

0. [x] Stop writing MDT patch files; removed the `patches/microdexed-touch-*.patch` exports (the history is in the `circle-port` branch).
1. [x] **Teensy build** of the `circle-port` branch (2026-10-26): `tools/teensy-build.sh [-f "-D FLAG"] [ENV ...]` (PlatformIO; default `psram-capacitive` and `progmem_capacitive`, logs in `MicroDexed-touch/.pio/`). Both build with the port's MDT commits. Baseline (MDT `de134983`):

   | Env | FLASH code + data | RAM1 variables + code, free | RAM2 variables, free |
   |---|---|---|---|
   | `psram-capacitive` | 728 520 + 947 324 | 208 256 + 244 616, **53 888** | 220 832, 303 456 |
   | `progmem_capacitive` | 657 892 + 4 253 072 | 216 512 + 233 864, **45 632** | 266 272, 258 016 |

   RAM1 (stack and local variables) is the tight one: new feature buffers go in `DMAMEM` (RAM2) or are allocated.
2. [x] **Platform gaps** (2026-10-26):
   - Shim (`addon/arduino`): `USBDriver::manufacturer()`, `product()`, `serialNumber()` as on the Teensy (`nullptr` while disconnected), set by the ports on connect with `setDeviceInfo()`: Circle from the USB MIDI device's properties, Linux from the ALSA client or virtual device name. `idVendor()`/`idProduct()` stay 0 (Circle's `CUSBMIDIDevice` doesn't expose them; MDT only needs the product name).
   - MDT (`midi_devices.cpp`, commit 33f08eca): `usb_midi_current` and `usb_midi_current_device()` give the device a handler's message is from; AfterTouchPoly is now registered on all three devices like the other channel messages. Realtime and system common messages stay on `midi_usb_1`, as upstream.
   - Checked: the desktop `midi` command lists `midi_usb_N: "product"` through the shim (virtual "My Kontrol M32": set on attach, cleared on detach); `tests/host` passes; the Pi with the M32 and the Jam connected; the Teensy builds (+24 bytes of code).
3. [x] **My Kontrol into MDT** (2026-10-26):
   - MDT: `mykontrol_protocol.{h,cpp}` (`MyKontrolProtocol`, port of `CMyKontrolHost` in Arduino C++, plus `BYE`), `mykontrol.{h,cpp}` (the mapping from `mdtnicontrol.cpp` and the My Kontrol parts of `circle_ni.cpp`, as direct calls), `virtual_input.{h,cpp}` (generic: encoder turns into the encoder positions, one detent per pass; pushes hold the button for 80 ms through the hardware button's edge detection; page jumps). Hooks: `MY_KONTROL_FILTER` in the USB host channel handlers and `mykontrol_sysex()` in the SysEx handler (`midi_devices.cpp`), `mykontrol_loop()` in `check_midi_devices()`, `virtual_input_menu_control()` in `lcdml_menu_control()`. Build flag `MY_KONTROL` (on in the port builds).
   - Ports: `mdtnicontrol.*` removed, `CMDTUSBMIDI`'s packet filter, `InjectPacket`, `FindMIDIDevice` and `SendPackets` too; the control command `mykontrol` calls `mykontrol_status()`. `BYE` before a requested reboot (netdebug shutdown handler) and on the desktop's `quit`.
   - Tests: `tests/host/mykontrol.sim` unchanged; new `navigation.sim` (4D push/back/turn through the main menu, all page buttons, Browser, `BYE` on quit), with the desktop control command `page` (the open page's function name) and the simulator's `expect mdtpage`, `expect connected` and `mdt CMD`. Pi: connects to the M32, target DX1, the Jam still attached.
   - Teensy (rule 6 found two problems the ports hide: `AudioNoInterrupts` needs `Audio.h`; custom drum samples exist in PSRAM builds only): with `-D MY_KONTROL`, `psram-capacitive` FLASH code 734 116 (+5.4 KB), RAM1 variables 208 928 (+640), free for locals 53 216; `progmem_capacitive` free 44 960. Without the flag, `virtual_input` adds 232 bytes of code. The cold code is `FLASHMEM`.
   - Changed: MDT's log lines for attach/connect are `DEBUG` only (MDT style), so the Pi's syslog no longer shows "mykontrol: Connected"; `mdtctl.py mykontrol` does. The crash safe mode no longer covers My Kontrol (it is part of MDT now).
4. [x] **Page jumps** (2026-10-26): `virtual_input_shortcut(1..4)` in MDT (main menu, voice select, pattern editor, song) next to `virtual_input_jump_*()`; `circle_take_shortcut` and its `MDT_CIRCLE` block in `UI.cpp` are gone. The port only reports the board's S1..S4 (and the control port's `goto`): `CMDTInput::DeliverShortcut()` from the sketch's loop context hands them to the virtual input. Tests: `navigation.sim` presses S1..S4 (`mdt inject s N`); on the Pi, `inject s 2` / `s 3` switch the keyboard's target to DX1 / DRUMS.
5. [ ] **Maschine Jam into MDT:**
   - [x] MDT `maschine_jam.{h,cpp}` (2026-10-26): report decoding, LED state (mono, RGB, strips), the APC translation and the strip bars, behind a raw HID interface (`maschine_jam_attach(send)`, `maschine_jam_report()`); flag `MASCHINE_JAM` (needs `APC=2`): the Jam takes the APC's place (`apc()`, `apc_source()`). `circle_ni.cpp` is gone.
   - [x] Circle: `app/mdt/mdtjam.cpp` is a raw HID function for 17cc:1500 (queue of input reports, synchronous output reports), registered with `CUSBDeviceFactory`; MDT no longer links `addon/nicontrol`. Pi: the Jam attaches; the control command `jam` is `maschine_jam_command()`.
   - [x] Linux: `host/hosthid.cpp` with `vhid attach 17cc:1500 / send HEX / detach`, `tools/jam_sim.py` (device side: buttons, pads, strips; keeps the LEDs), `tests/host/jam.sim` (scroller, pattern editor colours, velocity mode with strip bars, a strip editing a velocity, Shift light). `run.sh` picks the simulator from a `# simulator:` line.
   - [x] Linux: `hidraw` for a real Jam on the PC (`host/hosthid.cpp`: scans `/sys/class/hidraw` for 17cc:1500 once a second, reads in a thread, hotplug; off with `--no-alsa`). Tested with the Jam on the PC: attached, LEDs, input events.
   - [ ] Teensy: a `USBHIDInput` driver claiming the Jam's vendor collection (open question below). Teensy builds with `-D MY_KONTROL -D APC=2 -D MASCHINE_JAM`: `psram-capacitive` FLASH code 740 900, RAM1 free 52 768.
6. [x] **Clean-up** (2026-10-26): the `MDT_CIRCLE` hooks left in MDT are all rule 3: the renderer and touch (`ILI9341_t3n.*`, `XPT2046_Touchscreen.cpp`), the PSRAM clock and test (`MicroDexed-touch.ino`, `system_tests.cpp`: no FlexSPI2 on the Pi), the interrupt save of `ambient_garden_impl.h` (the cross-core audio lock) and the PSRAM zeroing (`malloc()` zeroes). No `MDT_HOST` in MDT. The port's `app/mdt/` holds the kernel, display, touch, input (S1..S4 to `virtual_input_shortcut()`), USB MIDI and the Jam's HID transport.
7. [ ] **Teensy hardware test** (`MYKONTROL_UPSTREAM_PLAN.md` section 5; a Jam test table), then the upstream questions and PRs (one per feature, plus the bug fixes).

Each step is a milestone with commits in all touched repos (MDT, port, Circle).

## 6. Coordination

The My Kontrol and Jam mappings are still being worked on (separate sessions). Until steps 3 and 5, mapping changes on the port side continue; each move starts from the current state and keeps the `.sim` tests green, so it also checks that nothing was lost. After a move, mapping changes go to MDT only.

## 7. Open questions

- **Jam on the Teensy:** can USBHost_t36 claim the Jam's HID interface (vendor-defined usage page) with `USBHIDInput` or `RawHIDController`, and do its output reports (0x80–0x82, up to 89 bytes) fit? Probe with a Teensy before step 5's Teensy part.
- **Teensy RAM:** the protocol buffers and LED state are small (about 1 KB each), but MDT's RAM1 is tight; step 1 gives the baseline.
- **Upstream interest:** My Kontrol and the Jam as default-off flags, or on by default like APC?
