# Linux desktop build of the MDT port: plan

Goal: run the ported MicroDexed-touch as a desktop program on Linux (x86-64), with the same sources as the Circle build, for:
- fast iteration: about 10 s rebuild and start instead of deploy plus a 25 s reboot; gdb, perf;
- AddressSanitizer and UndefinedBehaviorSanitizer (they would have caught the Braids out-of-bounds read and the code GCC deleted for undefined behaviour);
- headless UI screenshots (`tools/uiwalk.py` against localhost), e.g. for the Phase B layout work, also in CI;
- a playable desktop MDT with any ALSA MIDI keyboard.

## Survey (2026-10-26)
Every source of the Circle build compiled with host `g++ -fsyntax-only -std=gnu++17 -fsigned-char` and the build's defines:
- **MDT and third-party sources:** 60 of 81 compile unchanged. With two shims, 78 compile: a `sys/_stdint.h` stub (newlib, included by `sequencer.h`) and `itoa`/`utoa` (newlib, not glibc).
- **Last 3 MDT files** (`UI.cpp`, `ui_mdtracker.cpp`, `voice_categories.cpp`): a `basename()` redeclaration that clashes with glibc, and `strchr()` returning `const char *` in C++.
- **Libraries:** synth_dexed 16/16, teensy-audio 43/45, Teensy core 7/13. Every failure is a file that includes Circle headers, except `WString.cpp` (`utoa`).
- **Same ABI assumptions:** the Circle build already uses `-fsigned-char` and is 64-bit, so x86-64 behaves the same.
- **Concurrency is already solved.** The port runs the sketch, audio and timers truly in parallel, with the cross-core audio lock (`teensyaudio_platform.h`). Threads have the same semantics.
- **Display:** the drawing code (`ili9341emu`, `nativefont`) and the MDT hooks (`drawChar`, lines, circles, touch, shortcuts) don't depend on Circle.

## Design
- **`port/host/`** holds the host build: `Makefile`, `shim/` (newlib-isms and a small subset of Circle's API) and the host platform files.
- **Threads are "cores".** Each thread gets a core number (thread-local), so `CMultiCoreSupport::ThisCore()` and the audio lock work unchanged:

  | Core | Circle | Host thread |
  |---|---|---|
  | 0 | Circle, `setup()`/`loop()`, USB | sketch thread |
  | 1 | audio (polling I2S DMA) | audio thread |
  | 2 | hang monitor, display refresh, touch | main thread: SDL window and events |
  | 3 | TeensyTimerTool, input polling | timer thread |

- **Circle shim headers** (`host/shim/circle/*.h`): logger, multicore, types, util and the like, so portable files of the Arduino addon (`timertool.cpp`, `sd.cpp`, most of `arduino_core.cpp`) build unchanged. Anything bigger gets a host file instead (`arduino_time`, the audio platform and device, the kernel).
- **`MDT_CIRCLE` keeps meaning "port build".** All MDT patches are platform-neutral hooks into port code. Host-only code tests `MDT_HOST`.
- **Shared source list:** the MDT object list moves from `app/mdt/Makefile` into `app/mdt/mdt-sources.mk`, used by both builds.
- **Zeroed heap:** `--wrap=malloc` only covers our own objects on Linux (`new` in the shared libstdc++ isn't wrapped), so the host build also overrides `operator new` to zero memory.

## Platform layer to write

| Circle part | Host replacement | Rough lines |
|---|---|---|
| `kernel.cpp`, `main.cpp` | `host/main.cpp`: the threads above | 250 |
| `arduino_time.cpp` | `clock_gettime`, `nanosleep` | 80 |
| `arduino_core.cpp` (serial ports, temperature) | shim stubs; `Serial` to stdout | 50 |
| `platform_circle.cpp` (lock, cycle counter) | `platform_host.cpp`: same lock, `clock_gettime` | 100 |
| `teensyaudiodevice.cpp` (I2S DMA) | SDL2 audio callback (later ALSA/PipeWire), `update_all()` every 128 frames | 200 |
| `sd.cpp` | unchanged on FatFs, with a disk-image backend (`diskio`) | 80 |
| `usbhost.cpp`, `mdtusbmidi.cpp` | ALSA sequencer port "MDT" feeding the `MIDIDevice` queues | 200 |
| `mdtdisplay`, `mdttouch`, `mdtinput` | SDL window (480×320 canvas, ×2); mouse = touch; keys = encoders, pushes, S1–S4 via the existing inject paths | 250 |
| `wire.cpp`, board drivers, EEPROM | stubs; EEPROM saved to a file | 80 |
| `netdebug` (control port) | the same UDP 5000 commands (`inject`, `screenshot`) on POSIX sockets | 150 |

## Decisions
- **SD storage: FatFs on a disk image of the card.** `sd.cpp` stays unchanged and behaves exactly like the card, including FAT's case-insensitive filenames, which MDT's paths rely on. The image is made with `dd` from the card or with mtools from a directory, and edited with mtools. The alternative, rewriting `sd.cpp` on a host directory, makes filename case a source of bugs.
- **SDL2 first** for the window, input and audio (one dependency). An ALSA/PipeWire backend for low latency, or JACK, can come later.

## Steps
1. **Build skeleton:** shims and stub platform until `setup()` runs headless (logs to stderr, no audio, display or SD). Done.
2. **SDL display and input:** the UI is usable. Done.
3. **Control port** and headless `uiwalk.py`. Done.
4. **Audio** (SDL2). Done.
5. **SD image** (FatFs on a file). Works, see the status; to do: test saving.
6. **ALSA MIDI.** Done, with virtual devices and a controller simulator.
7. Optional: sanitizer build target, CI screenshot job.

## Status
- **Step 1 done (2026-10-26).** `make -C host` builds `host/build/mdt`; `setup()` completes and `loop()` runs. The audio graph renders 344.5 blocks/s (44100/128), with no output yet. FatFs on an image file (`--sd IMAGE`) is already in, untested: without an image the sketch reports no SD card.
  - Shared lists: `app/mdt/mdt-sources.mk`, `addon/teensyaudio/sources.mk`, `addon/synthdexed/sources.mk`; the Circle kernel builds as before.
  - **64-bit bug found:** `extmem8.cpp` (`AudioExtMem8::read()`/`write()`) kept heap addresses in `uint32_t`. Harmless on the Pi (Circle's heap is below 4 GB), a crash on Linux. Fixed in the circle-port branch.
  - **Sanitizer run** (`SANITIZE=1`, 40 s, headless): after the zeroing `operator new`, only left shifts of negative values (`synth_pinknoise.cpp`, Braids `analog_oscillator.cpp`, `dspinst.h`), which GCC defines. Before it, objects created with `new` were not zeroed (ASan fills them with 0xBE), which crashed `AudioEffectModulatedDelay::update()`: MDT relies on a zeroed heap. ASan also reported `mdaEPiano::setPolyphony()` freeing a `new[]` array with `delete` (harmless; masked now by the override).
- **Step 2 done (2026-10-26): the SDL window.** `hostwindow.cpp` shows the canvas (scaled, resizable, aspect kept) and takes touch (mouse), encoders and S1–S4 (keys, see `mdt --help`), screenshots (F12, SIGUSR1). The input path is the Pi's: `mdtinput.cpp` and `zynmcp.cpp` compile unchanged on a virtual board (`hostboard.cpp`): the I2C shim answers as the MCP23017 at 0x20, with held keys as pressed inputs; turns use `CMDTInput::Inject()`. Test aid: `--replay F1,Down,Return,touch:X:Y`.
  - The SD image works too (step 5 mostly done): `tools/mksdimage.sh` makes `host/sd.img` from `MicroDexed-touch/addon/SD`. It must be at least 1 GB: `check_internal_sd_card()` computes the size in whole GB and treats 0 as no card. The default is a 2 GB sparse file (38 MB on disk). With it, the voice page and performance match the Pi.
  - CPU: the timer thread sleeps 50 µs between polls, the sketch thread 200 µs between `loop()` calls (both spin on the Pi); about 5 % per thread.

- **Step 3 done (2026-10-26): the control port.** `hostcontrol.cpp` answers the Pi's UDP commands on 127.0.0.1:5000 (`--port`): `ping`, `uptime`, `quit`, `inject ...` (including `touch`), `inputs`, `touch`, `mdtstats`, `screenshot` (to the sender's port 5002). With `--headless` there is no window at all. `tools/uiwalk.py --host 127.0.0.1` screenshots all 56 pages in 1:48, the same pages as on the Pi.

- **Step 4 done (2026-10-26): audio output.** `hostaudio.cpp` renders in SDL2's audio callback (PipeWire here), 256 frames per buffer by default (`--audio-buffer`), and SDL's audio thread becomes "core" 1. Without a window, or with `--no-audio`, the null output renders in real time as before. `--record FILE.wav` records the output, a test aid: starting the sequencer from the main menu (`inject touch 293 142`) records the drum pattern at 102 BPM (beats every 585 ms, sixteenths every 150 ms). SDL's dummy audio driver runs about 6 % fast, so use the null output for timing tests.

- **Step 6 done (2026-10-26): MIDI and controller development.** `hostmidi.cpp` implements the Pi's `CMDTUSBMIDI` (`app/mdt/mdtusbmidi.h`) on desktop MIDI devices, so the sketch's `midi_usb_1..3` and `CMDTNIControl` (My Kontrol, `mdtnicontrol.cpp` and Circle's `CMyKontrolHost`, both unchanged) work as on the Pi:
  - **ALSA sequencer:** client "MicroDexed-touch". A client is one "USB device", its ports are the cables in order (as snd-usb-audio exposes a USB MIDI device). Hardware clients are connected automatically (with hotplug), others by name with `--midi-connect PATTERNS`, or by hand to `MicroDexed-touch:in`. Tested with a Python rtmidi port playing Dexed instance 1.
  - **Virtual devices** over the control port (`vmidi attach NAME`, `vmidi send HEX`, packets back as `vmidi HEX`): no ALSA needed, deterministic, works headless.
  - **`tools/mykontrol_sim.py`:** a simulated M32 with My Kontrol firmware (handshake, buttons, knobs, 4D, views, keys; shows the page, knob values, lights, transport and popups MDT sends). Interactive, or scripted with `-c` and `expect` checks.
  - **`tests/host/run.sh`:** runs `tests/host/*.sim` against a headless MDT (own control port 5100, `--no-alsa`). `mykontrol.sim` covers the start target, knobs, Browser, transport and views.
  - The simulator found two bugs in `mdtnicontrol.cpp`, on the Pi too: before any instrument page the keyboard showed "DX1 / MIDI channel 1" while DX1 is on its configured channel (now `circle_default_target()` in `circle_ni.cpp`); and back from the Channel view on a page without an instrument, the Instrument view kept "Channel N" instead of the instrument followed last.
  - A real controller plugged into the PC works through ALSA if its client name contains what the code looks for ("My Kontrol" for the M32). Tested 2026-10-26 with the M32: host mode as on the Pi. It needed MDT's out port subscribed to the device's ports: a kernel client opens its USB device only while subscribed, direct sends failed with ENODEV before. `--midi-trace` logs the messages to and from ALSA devices.
- **Controller development loop:** edit the mapping (MDT `mykontrol.cpp`; before 2026-10-26 `mdtnicontrol.cpp`, `circle_ni.cpp`), `cmake --build host/build` (seconds), `tests/host/run.sh` or the simulator interactively next to the window; then the Pi (or Teensy) with the real keyboard. The planned upstream module (`MYKONTROL_UPSTREAM_PLAN.md`) can be tested the same way: its USB host hooks see the virtual device like any USB MIDI device.

- **On-screen controls (2026-11-26).** `--controls` (default when SDL reports a touch device, or with the first finger on the window; `--no-controls`) gives the window the Android build's controls (`core/hostcontrols.cpp`, `CHostControls`, shared with `android/androidwindow.cpp`): an RGB565 buffer of the window's aspect ratio with the canvas centred (at least 48 buffer pixels per margin, else the canvas shrinks), the encoder strips and S1–S4 in the margins, scaled to the window. The mouse (one pointer) and each SDL finger go either to the canvas (one at a time, MDT's touch) or to a control; touch-synthesized mouse events are ignored then. The initial window is 1280×640 at `--scale 2` (buffer 640×320, 80-pixel margins); maximized on a 1280×800 tablet (Duet, niri) the buffer is 576×360 (the canvas at 2.2×, 48-pixel margins, 20 rows above and below). Without the controls the window is as before. Screenshots: F12 / SIGUSR1 the canvas as before; Shift+F12 / SIGUSR2 the window's buffer (`mdt-window-N.png`). Test aids on the control port (`CHostControl::SetCommandHandler()`, from `hostwindow.cpp`): `window` (the layout and the controls' rectangles), `window WxH` (resize), `pointer down|move|up N X Y` (buffer pixels, routed as a finger), `winshot FILE`; `--replay touch:X:Y` goes through the same routing (canvas pixels, outside the canvas: the controls).

- **CMake (2026-10-26):** the Makefile is replaced by `host/CMakeLists.txt` (see `ANDROID_PORT_PLAN.md` step 1b); `host/` is split into `core/` and `linux/`.

## Pitfalls
- **PSRAM:** `extmem_malloc` uses the normal heap. A 16 MB cap could mimic the Teensy's limit.
- **Hardware-only features** (I2C encoders, the MCP23017, the ADC) become stubs.
- **Timing:** x86 is much faster than the Pi's core 0; timing bugs may hide on the desktop.
