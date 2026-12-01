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
| `teensyaudiodevice.cpp` (I2S DMA) | JACK or SDL2 audio callback (resampled to the device rate), `update_all()` every 128 frames | 200 |
| `sd.cpp` | unchanged on FatFs, with a disk-image backend (`diskio`) | 80 |
| `usbhost.cpp`, `mdtusbmidi.cpp` | ALSA sequencer port "MDT" feeding the `MIDIDevice` queues | 200 |
| `mdtdisplay`, `mdttouch`, `mdtinput` | SDL window (480×320 canvas, ×2); mouse = touch; keys = encoders, pushes, S1–S4 via the existing inject paths | 250 |
| `wire.cpp`, board drivers, EEPROM | stubs; EEPROM saved to a file | 80 |
| `netdebug` (control port) | the same UDP 5000 commands (`inject`, `screenshot`) on POSIX sockets | 150 |

## Decisions
- **SD storage: FatFs on a disk image of the card.** `sd.cpp` stays unchanged and behaves exactly like the card, including FAT's case-insensitive filenames, which MDT's paths rely on. The image is made with `dd` from the card or with mtools from a directory, and edited with mtools. The alternative, rewriting `sd.cpp` on a host directory, makes filename case a source of bugs.
- **SDL2 first** for the window, input and audio (one dependency). A native JACK client came later (2026-11-26, below); an ALSA backend could follow.

## Steps
1. **Build skeleton:** shims and stub platform until `setup()` runs headless (logs to stderr, no audio, display or SD). Done.
2. **SDL display and input:** the UI is usable. Done.
3. **Control port** and headless `uiwalk.py`. Done.
4. **Audio** (SDL2). Done.
5. **SD image** (FatFs on a file). Works, see the status; to do: test saving.
6. **ALSA MIDI.** Done, with virtual devices and a controller simulator.
7. Optional: sanitizer build target, CI screenshot job.
8. **SDL3 native** (planned 2026-11-26, after the rotation was confirmed on the S3): SDL2 only gets fixes; both this desktop and Alpine / nura ship SDL2 as `sdl2-compat` 2.32 on SDL3 3.4, so SDL3 already runs underneath and the switch only drops the compat layer. SDL is in three files, about 85 calls: `linux/hostwindow.cpp` (window, renderer, rotation, events, touch / fingers), `linux/sdlaudio.cpp` (the fallback audio: SDL3's audio streams replace the callback; JACK is the main output now), `linux/main.cpp`. Mostly renames (`SDL_EVENT_*`, bool returns, `SDL_CreateWindow` / renderer signatures; SDL's rename script and migration guide), CMake `sdl3`, the APKBUILD's `sdl3-dev`; Android doesn't use SDL. About half a day. It doesn't bring multitouch (SDL2's finger events already give each finger; the on-screen controls route per finger; MDT's own touch takes one point) nor fix Wayland reporting no touch device at start (that's SDL3 code already: the first-finger fallback or `--controls`).

## Status
- **Step 1 done (2026-10-26).** `make -C host` builds `host/build/mdt`; `setup()` completes and `loop()` runs. The audio graph renders 344.5 blocks/s (44100/128), with no output yet. FatFs on an image file (`--sd IMAGE`) is already in, untested: without an image the sketch reports no SD card.
  - Shared lists: `app/mdt/mdt-sources.mk`, `addon/teensyaudio/sources.mk`, `addon/synthdexed/sources.mk`; the Circle kernel builds as before.
  - **64-bit bug found:** `extmem8.cpp` (`AudioExtMem8::read()`/`write()`) kept heap addresses in `uint32_t`. Harmless on the Pi (Circle's heap is below 4 GB), a crash on Linux. Fixed in the circle-port branch.
  - **Sanitizer run** (`SANITIZE=1`, 40 s, headless): after the zeroing `operator new`, only left shifts of negative values (`synth_pinknoise.cpp`, Braids `analog_oscillator.cpp`, `dspinst.h`), which GCC defines. Before it, objects created with `new` were not zeroed (ASan fills them with 0xBE), which crashed `AudioEffectModulatedDelay::update()`: MDT relies on a zeroed heap. ASan also reported `mdaEPiano::setPolyphony()` freeing a `new[]` array with `delete` (harmless; masked now by the override).
- **Step 2 done (2026-10-26): the SDL window.** `hostwindow.cpp` shows the canvas (scaled, resizable, aspect kept) and takes touch (mouse), encoders and S1–S4 (keys, see `mdt --help`), screenshots (F12, SIGUSR1). The input path is the Pi's: `mdtinput.cpp` and `zynmcp.cpp` compile unchanged on a virtual board (`hostboard.cpp`): the I2C shim answers as the MCP23017 at 0x20, with held keys as pressed inputs; turns use `CMDTInput::Inject()`. Test aid: `--replay F1,Down,Return,touch:X:Y`.
  - The SD image works too (step 5 mostly done): `tools/mksdimage.sh` makes `host/sd.img` from `MicroDexed-touch/addon/SD`. It must be at least 1 GB: `check_internal_sd_card()` computes the size in whole GB and treats 0 as no card. The default is a 2 GB sparse file (38 MB on disk). With it, the voice page and performance match the Pi.
  - CPU: the timer thread sleeps 50 µs between polls, the sketch thread 200 µs between `loop()` calls (both spin on the Pi); about 5 % per thread. (Since 2026-11-26 both sleep longer when idle, see "Audio output and idle CPU".)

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

- **On-screen controls (2026-11-26).** `--controls` (default when SDL reports a touch device, or with the first finger on the window; `--no-controls`) gives the window the Android build's controls (`core/hostcontrols.cpp`, `CHostControls`, shared with `android/androidwindow.cpp`): an RGB565 buffer of the window's aspect ratio with the canvas centred (at least 48 buffer pixels per margin, else the canvas shrinks), the encoder strips and S1–S4 in the margins, scaled to the window. The mouse (one pointer) and each SDL finger go either to the canvas (one at a time, MDT's touch) or to a control; touch-synthesized mouse events are ignored then. The initial window is 1280×640 at `--scale 2` (buffer 640×320, 80-pixel margins); maximized on a 1280×800 tablet (Duet, niri) the buffer is 576×360 (the canvas at 2.2×, 48-pixel margins, 20 rows above and below). Without the controls the window is as before. The mouse cursor (2026-11-27): off by default with a touch screen or on kmsdrm, where SDL draws one on the panel (`--cursor`, `--no-cursor`). Screenshots: F12 / SIGUSR1 the canvas as before; Shift+F12 / SIGUSR2 the window's buffer (`mdt-window-N.png`). Test aids on the control port (`CHostControl::SetCommandHandler()`, from `hostwindow.cpp`): `window` (the layout and the controls' rectangles), `window WxH` (resize), `pointer down|move|up N X Y` (buffer pixels, routed as a finger), `winshot FILE`; `--replay touch:X:Y` goes through the same routing (canvas pixels, outside the canvas: the controls).
- **Rotation (2026-11-26).** `--rotate 0|90|180|270` (or `MDT_ROTATE`, the option wins) draws the window rotated clockwise, for a portrait panel without a compositor (Samsung S3 on postmarketOS, SDL's kmsdrm: neither kmsdrm nor the display planes rotate; Zynthian uses `ZYNTHIAN_UI_ROTATION=90` there). The layout is the landscape one for the rotated window size: the buffer (with the controls) or the canvas is laid out for 1280×720 on a 720×1280 panel (buffer 576×324, the canvas at 2.2×) and drawn with `SDL_RenderCopyEx()` into the rotated logical size; 90 puts the buffer's top at the panel's right edge (upright with the phone turned counter-clockwise, home key on the right), 270 at the left edge. The mouse and fingers map back through the inverse rotation (`CHostWindow::ToBuffer()`), so the strips turn with "up" on the rotated screen. Unrotated (buffer) coordinates stay for `pointer`, `--replay touch:X:Y`, `winshot` and Shift+F12 / SIGUSR2 (F12 / SIGUSR1: the canvas as always); new test aids: `finger down|move|up N X Y` (an SDL finger event at window pixels, through the rotation) and `screen FILE` (the presented window read back from the renderer, rotated). Checked on the desktop (Wayland, GL and software renderers; 720×1280 at 90 and 270, 1280×720 at 180): S1..S4, strip drags and canvas taps by `finger` at window pixels give the same pages, menu positions and touch points as `pointer` unrotated, and `screen` equals the rotated `winshot` pixel for pixel. The offscreen driver's read-back is wrong after a window resize (rows missing, also unrotated), so `screen` needs a real driver. The log names the renderer (`Renderer opengl`, `software`, ...).

- **Audio output and idle CPU (2026-11-26).** For the Alpine / nura package on phones and tablets: with SDL's JACK driver (sdl2-compat on SDL3) a real jackd refused the connection ("Cannot connect ports owned by inactive clients"), and idle MDT took most of a core.
  - **JACK** (`linux/jackaudio.cpp`, built when pkg-config finds `jack`; `-DJACK=OFF` without): client `microdexed-touch`, ports `out_l`, `out_r`; `jack_activate()` first, then connected to the first two physical playback ports (`--jack-connect auto`), to given ports (`--jack-connect L,R`) or not at all (`--jack-connect none`, for zynthian or the user to route). It renders in the process callback at the server's rate and period: `CHostAudio::RenderResampled()` interpolates the engine's 44100 Hz blocks (Catmull-Rom, a 3-frame history; any period size, nothing blocks but the audio lock). Server gone (shutdown callback): the null output takes over (logged). Xruns are counted and logged every 10 s at most. Tested with pipewire-jack (libjack of PipeWire 1.6) at 48 kHz with periods 1024, 480, 256 and 64 (`PIPEWIRE_QUANTUM=480/48000`): the recorded port output matches the interpolator model to float precision (no lost or doubled frames across periods), pitch and level as the engine's `--record` file; against an ideal (polyphase) resampler the cubic is ~42 dB down on a bright Dexed tone. The server gone was tested by destroying the client node (`pw-cli destroy`).
  - **Selection:** `--audio-driver auto|jack|sdl|none`; auto (default) is JACK if a server is running (`JackNoStartServer`), else SDL. Headless stays without audio unless `--audio` or `--audio-driver` (the tests rely on the null output). The SDL output now also runs at the device's rate (`SDL_AUDIO_ALLOW_FREQUENCY_CHANGE`, float) with the same interpolation instead of SDL's resampler. Headless, SDL's signal handlers are off (SIGTERM used to be ignored with `--headless --audio`).
  - **No audio output** (headless, open failed, server gone): `CHostAudio::RunNull()` renders paced by `clock_nanosleep()` at the block rate (344.5 blocks/s), as before.
  - **Idle CPU, port side:** the timer thread sleeps until its next timer or input poll (at most 1 ms; woken when a timer is started from another thread) instead of every 50 µs; the sketch thread runs `loop()` every 200 µs for 100 ms after input (MIDI packet, HID report, window event, touch, control port command, on-screen control) and once per ms otherwise (`host_app_wake()`); a waiter for the audio lock spins 100 times, yields 100 times, then sleeps 20 µs at a time (the audio thread holds the lock for a whole `update_all()`); `update_all()` times each object only every 16th update on the host builds (clock_gettime() per object was ~11 % of the audio thread; MDT reads only the totals); the window uploads and presents only when the canvas, the controls or the window changed (`window` reports `presents N`). Threads are named (`mdt-sketch`, `mdt-timer`, `mdt-audio-null`, `mdt-alsa-midi`, `mdt-hidraw`, `mdt-jack-xruns`).
  - **Measured** on the desktop (x86-64, per thread, % of one core, 10 s, the start page): headless idle: sketch 5.2 -> 1.3, timer 1.3 -> 0.2, audio (null) 4.8 -> 4.6, total 11.3 -> 6.1; headless playing (102 BPM pattern): 12.5 -> 7.6; windowed (Wayland) idle: audio 5.9 (SDL) -> 4.6 (JACK) / 4.9 (SDL), main thread 1.1 -> 0.5, total 14.4 -> 6.7 (JACK) / 7.0 (SDL); windowed playing: 18.8 -> 9.7 (JACK). What remains is MDT's: the audio graph renders ~5 % idle (on silence: the mixers' `applyGainThenAdd()` ~27 % of it, SVF filters, the multiband compressor, plate reverb), `lcdml_menu_control()` searches the menu (`OTHER_getIDFromFunction()`) in every `loop()` (about half of the sketch thread), `ag_drain_midi_out()` takes the audio lock in every `loop()`; pages that animate redraw the canvas about 14 times a second (the voice select page's scrolling name, the MIDI channels page's blinking cursor), the mixer and drums pages not at all.

- **Memory locking (2026-11-26).** So the audio thread takes no page faults (code or tables evicted from the page cache, first touches of buffers), `linux/memlock.cpp` locks memory when `setup()` has returned (buffers, sample pools and delay lines allocated), on the sketch's thread before the first `loop()` (`host_app_set_setup_handler()`). Default on in the Linux front end, also headless; `--no-mlock` or `MDT_MLOCK=0` (the option wins) turn it off; not on Android. MDT's own memory is bounded (Teensy 4.1: at most 16 MB PSRAM): the binary's segments (about 4 MB: code 1.7, const 1.4, data+bss 0.9), the "PSRAM" (`extmem_malloc()`, the heap: 4 MB at boot with the default performance), the audio threads' stacks.
  - **Unlimited `RLIMIT_MEMLOCK`** (OpenRC service on the S3), `CAP_IPC_LOCK`, or a limit of at least 2 x VmSize + 256 MB: `mlockall (MCL_CURRENT | MCL_FUTURE | MCL_ONFAULT)`: resident pages and every page touched later are locked, untouched mappings (Mesa's, LLVM's) stay unloaded; then MDT's own memory is populated with `madvise (MADV_POPULATE_READ / _WRITE)` (Linux 5.14; else `mlock()`), without writing to it. `VmLck` then counts whole mappings (on the desktop headless 113 MB of 114 MB VmSize), the resident locked size is `Locked` in `/proc/self/smaps_rollup` (PSS, shared pages count in part). `MCL_ONFAULT` needs Linux 4.4 (`EINVAL` before: the fallback). With a finite limit `MCL_FUTURE` would make later `mmap()`s fail at the limit, hence the margin.
  - **Else** (8 MB in a systemd session, this desktop; probably the Duet) **or when `mlockall()` fails:** `mlock()` of MDT's own memory in 64 kB steps as far as the limit allows (less a reserve of 512 kB, at most 1/16, for PipeWire's / JACK's client libraries, which `mlock()` buffers), in this order: audio stacks, data+bss, code, const, PSRAM allocations, the resident pages of the anonymous mappings made since the window opened (the sketch's heap arena). Libraries' pages (libc, libm, libstdc++, SDL) are not locked then.
  - **Later:** PSRAM allocations of 64 kB or more (samples loaded later, `arduino_set_extmem_handler()` in `addon/arduino`) are populated, or locked while the limit allows (one warning when not). Each audio thread (SDL's, JACK's, the null output's) populates (and in the fallback locks) 256 kB of its stack below the frame of its first block (`CHostAudio::SetThreadHandler()`); the stack's bounds come from `/proc/self/maps` without `malloc()` (glibc's `pthread_getattr_np()` allocates, which gave the audio thread a 64 MB malloc arena).
  - **Log** (`memlock`): the mode (or why not `mlockall()`, with the limit), the kB per region, what was not locked and why, `Locked` (PSS), VmRSS, VmLck, the time (1-2 ms, 15 ms with Mesa).
  - **Measured** (desktop, x86-64, glibc, pristine SD image, 8 s after start): headless, no lock: VmRSS 16.0 MB, VmLck 0; 8 MB limit: VmRSS 17.5 MB, locked 7.7 MB (stacks 256 kB, data+bss 920 kB, code 1716 kB, const 1372 kB, PSRAM 3416 of 4048 kB; the rest and the heap over the limit); 4 MB: 3.8 MB (const in part, no PSRAM); 64 kB: 60 kB; 0: nothing, MDT runs. Windowed (SDL offscreen, PipeWire audio), 8 MB: VmRSS 144 MB, locked 7.6 MB. Unlimited (Docker, `--ulimit memlock=-1`, no `CAP_IPC_LOCK`): headless VmRSS 17.0 MB, `Locked` 12.6 MB PSS (VmLck 113 MB); offscreen VmRSS 178 MB vs 177 MB without locking (`MCL_ONFAULT`: no untouched mappings faulted in), VmLck 4.1 GB (llvmpipe's mappings). A 2 GB limit (>= 2 x VmSize + 256 MB) takes `mlockall()` too. setup() to loop() unchanged (370 ms). The Alpine package (musl, x86-64, r6, Docker, headless, non-root): unlimited: VmSize 18.1 MB, VmRSS 16.1 MB, `Locked` 15.7 MB, VmLck 18.1 MB (no glibc arenas: VmLck is close to the resident size); 8 MB: 7.7 MB locked (PSRAM 3152 of 4032 kB); 64 kB: 60 kB. musl's thread stacks are 128 kB: the audio stack prefault stops at its guard page (132 kB).
  - **Not done:** FLASHMEM (setup and UI code on the Teensy) into a cold section on the host (`__attribute__ ((cold))` / `.text.unlikely`) for i-cache and TLB locality: changes code generation (size optimised), no measurable gain expected next to locking.

- **CMake (2026-10-26):** the Makefile is replaced by `host/CMakeLists.txt` (see `ANDROID_PORT_PLAN.md` step 1b); `host/` is split into `core/` and `linux/`.

## Device status in the controls' margins (2026-12-01)

As Zynthian shows it in its top bar (zynthian-ui: zynthian_state_manager.py,
zynthian_gui_base.py; nura-builds checked the devices' sysfs), at the top of
the on-screen controls' margins (core/hoststatus.cpp, hostcontrols.cpp; not
shown without the controls):

- left: `DSP 34%`, MDT's own load: its rendering time per block
  (`AudioProcessorUsage()`) over the block's time, averaged over 200 ms. Not
  JACK's `jack_cpu_load()`: under pipewire-jack that is the whole graph's.
  Coloured as Zynthian's heart: green below 50 %, towards yellow up to 75 %,
  towards red up to 100 %. `XRUN` in red for a second after a dropout (a JACK
  xrun or a block rendered silent, `CHostAudio::GetSkipped()`).
- right: the battery `63%` (`+`: charging or a charger online; red at 15 %
  and below), from `/sys/class/power_supply`: the first supply of type
  Battery whose scope isn't Device (a pen's or a keyboard's battery is), its
  capacity and status, chargers of type USB/Mains online; read every 15 s,
  the mean of the last four readings (the S3's capacity is an estimate from
  the voltage). Without a battery (the N2, a PC) the CPU temperature `52C`.
- the CPU temperature: the hottest thermal zone of type `cpu*` or
  `x86_pkg_temp`, else the hwmon sensor `k10temp` / `coretemp`; also MDT's
  System Info page through `tempmonGetTemp()` (before: always 50).
- a thread `mdt-status` reads it all (sysfs reads can be slow: the S3's
  battery is an ADC); control command `status`: `load=34 dropout=0
  battery=63 charging=1 temp=52`; `MDT_SYSFS=DIR` reads sysfs from DIR (test
  aid, a fake battery).
- Android: the same code; sysfs is mostly closed to apps there, so it shows
  the load and, where readable, the rest (BatteryManager would be the way).

## Audio threads: measurements (2026-11-26)
Would rendering the graph on 2-4 threads (instruments in parallel, then the shared mixers and master effects serially) help the S3 (4x Cortex-A7, PipeWire-JACK, 48 kHz, 480-frame periods: idle 0.48, playing 0.64 of the period)?
- **Test aid:** control command `audioprof start [PERIOD RATE] | stop | dump [FILE]` (`core/hostaudioprof.cpp`): while on, `CHostAudio` updates the graph itself (`UpdateAllProfiled()`, the clock around every active object's `update()`) and times the block and `RenderResampled()` (the resampler without the blocks); off by default (one flag test per block). `PERIOD RATE` makes the null output render JACK-like periods through `RenderResampled()` (e.g. `480 48000`). The dump lists the 334 objects in update order with their C++ type, a name (the global they are, or the global pointer array pointing to them, from the executable's symbol table; "-" on Android, where the code is a library) and their connections. `tools/audioprof.py LABEL=DUMP ...` groups them (instruments up to the shared mixers = parallel tasks; shared mixers, delays, reverb, compressor, outputs = serial) and estimates N threads (serial + longest-first makespan of the tasks per block + 2 handoffs per block). Profiling costs ~9 µs per block on the desktop (334 clock reads, in `update_all` but not in the object sums).
- **Setup:** desktop Threadripper 3960X, GCC 16.2, RelWithDebInfo (`-O2 -g`, no `-march`), headless, null output in 480-frame periods at 48 kHz, 25-30 s windows, pristine SD image (default performance), `MDT_TEST_PORT`-style own port. **idle:** main menu, nothing sounding (a second run on the boot page: 136.3 vs 137.0 µs). **light:** a virtual USB MIDI device re-striking every 250 ms 4-note chords on Dexed 1 + 2 and the ePiano, single notes on MicroSynth 1 + 2, multisample 1 + 2 and granular / drum slices, drum samples (kick, snare, hat). **playing:** light plus 4-note chords on Dexed 3 + 4, Braids, Trio 1 and Analog 1 (MIDI channels set on the MIDI channels page) and LXR kick / snare / hat (`lxr channels 14 17`).
- **Per group,** µs per 128-frame block (2902 µs) and % of it:

| group | kind | idle | light | playing |
|---|---|---:|---:|---:|
| Dexed 1-4 (synths) | parallel | 4.6 (0.16 %) | 47.4 (1.63 %) | 98.1 (3.38 %) |
| Dexed chorus (4 instances) | parallel | 8.4 (0.29 %) | 8.0 (0.28 %) | 8.1 (0.28 %) |
| ePiano + its chorus | parallel | 4.8 (0.17 %) | 8.5 (0.29 %) | 8.4 (0.29 %) |
| MicroSynth 1 + 2 + bus | parallel | 5.7 (0.20 %) | 12.2 (0.42 %) | 12.2 (0.42 %) |
| Braids (voices, bus, flanger) | parallel | 7.0 (0.24 %) | 7.0 (0.24 %) | 12.8 (0.44 %) |
| Samples: 20 players, envelopes + filters, mixers (drums + multisample) | parallel | 4.6 (0.16 %) | 4.4 (0.15 %) | 4.6 (0.16 %) |
| LXR drums (one object, incl. its FX bus; renders all voices always) | parallel | 27.3 (0.94 %) | 26.8 (0.92 %) | 27.5 (0.95 %) |
| Granular | parallel | 1.6 (0.05 %) | 6.3 (0.22 %) | 6.4 (0.22 %) |
| Trio (2 x 8) | parallel | 7.1 (0.24 %) | 6.7 (0.23 %) | 15.4 (0.53 %) |
| Analog (2 x 8) | parallel | 7.2 (0.25 %) | 6.6 (0.23 %) | 19.3 (0.67 %) |
| Synth drums, Ambient Garden | parallel | 0.2 | 0.2 | 0.3 (0.01 %) |
| **parallel sum** | | **78.5 (2.70 %)** | **134.3 (4.63 %)** | **213.2 (7.35 %)** |
| delay sends + 2 master delays | serial | 15.2 (0.52 %) | 15.8 (0.54 %) | 16.6 (0.57 %) |
| reverb sends + plate reverb | serial | 13.4 (0.46 %) | 13.0 (0.45 %) | 13.6 (0.47 %) |
| master, sidechain, final mixers, sidechain fade | serial | 17.2 (0.59 %) | 17.8 (0.61 %) | 18.1 (0.62 %) |
| multiband compressor | serial | 10.3 (0.35 %) | 18.6 (0.64 %) | 18.1 (0.62 %) |
| Trio + Analog sum mixer (no output) | serial | 2.0 (0.07 %) | 2.0 (0.07 %) | 2.0 (0.07 %) |
| outputs, scope, meters | serial | 0.5 (0.02 %) | 0.4 (0.01 %) | 0.5 (0.02 %) |
| **serial sum** | | **58.5 (2.02 %)** | **67.8 (2.34 %)** | **68.8 (2.37 %)** |
| **objects** | | **137.0 (4.72 %)** | **202.1 (6.96 %)** | **282.0 (9.71 %)** |
| resampler (per 480-frame period) | serial | 4.0 µs (0.04 % of the period) | 3.7 µs | 3.9 µs |
| period (480 frames, 10 ms) | | 509 µs (5.1 %) | 731 µs (7.3 %) | 1008 µs (10.1 %) |

- **Parallel share:** 57 % idle, 66 % light, 76 % playing. The largest task is LXR drums (27 µs, constant), then a playing Dexed instance (21-28 µs with 4 voices); at idle LXR bounds 3 and 4 threads alike.
- **Estimate** (speedup of the graph; handoffs 2 per block = ~7 per period): desktop (handoff 2 µs) idle 1.34x / 1.53x / 1.53x for 2 / 3 / 4 threads, light 1.44x / 1.73x / 1.88x, playing 1.56x / 1.95x / 2.22x. **S3,** scaled by 9.4 (S3 idle 0.48 / desktop idle period 5.1 %; the light state projects to 0.69 against the S3's measured 0.64 playing), handoff 10 / 30 µs: idle 1.36 / 1.31x (2), 1.56 / 1.49x (3 and 4): 0.48 -> 0.35 / 0.37 (2), 0.31 / 0.32 (3, 4); light (= the S3's playing) 1.46 / 1.42x, 1.76 / 1.70x, 1.92 / 1.84x: 0.64 -> 0.44 / 0.45, 0.36 / 0.38, 0.33 / 0.35; playing (everything, ~0.91 of the period on the S3 now) 1.58 / 1.54x, 1.98 / 1.92x, 2.26 / 2.18x: 0.91 -> 0.58 / 0.59, 0.46 / 0.47, 0.40 / 0.42. The resampler is negligible (0.04 %).
- **Caveats:** one scale factor for all groups (A7 / x86 ratios differ per kernel: NEON float vs Dexed's integer code, memory-bound mixers); the A7's shared 512 KB L2 and memory bandwidth with 3-4 instruments at once; PipeWire, the sketch and display threads want cores too (4 threads on 4 cores leave none); workers must be real-time (JACK's `jack_client_create_thread()`), and waking a sleeping worker on an A7 can cost more than 30 µs; the S3 numbers should be checked with `audioprof` on the S3 itself (the per-object clock costs more there).
- **Update order:** 322 connections point backwards in the update list (the destination gets the block one update later): the chains created at run time (Dexed, Braids, samples) come after the static mixers, so at the output Dexed, MicroSynth, Braids, granular and Trio are 1 block (2.9 ms) and the drum samples 3 blocks (8.7 ms) later than the ePiano and LXR drums (also on the Teensy). A threaded scheduler would sort the list by data flow first (only real feedback: the delays' feedback and the two delay send mixers feeding each other); with today's order the master, reverb and delay send mixers would need a third phase.
- **Cheaper first:** at idle 42 % of the graph runs for silence (LXR 27 µs, Trio + Analog 14 µs on channel OFF, Braids 7 µs, the Dexed choruses 8 µs): skipping silent instruments and effects (MDT) would give up to 1.7x at idle (57 of 137 µs), more than 3 or 4 threads (1.53x), without handoffs.
- **Design sketch (port side, `addon/teensyaudio/AudioStream.cpp` is the port's):** (1) when connections change, sort the update list by data flow and partition it: each instrument's subgraph up to the first shared mixer is a task (derived from the graph, or later named by MDT), the rest is the serial tail; (2) make the block pool (`allocate()` / `release()`, the free mask) and `ref_count` thread safe (atomics or per-thread caches); `inputQueue` stays per object, a task's objects run on one thread in list order; (3) per block the audio thread wakes N-1 RT workers, all take tasks longest first, a barrier, then the audio thread runs the serial tail (mixers, delays, reverb, compressor, output) under the audio lock as now; (4) fewer handoffs: render all blocks of a period per task before the barrier (needs queues of 4 blocks per input and more `AudioMemory`). The audio lock serializes the UI and parameter changes against rendering, but not tasks against each other: two tasks running at the same time must not write shared state (writable globals, static scratch buffers, shared delay lines). So before an engine's chain goes on a worker it needs an audit, or only whitelisted tasks run in parallel (multicore-plugins' remark, 2026-11-27; the plugin rule "state only in the instance", checked on the map file, is the same condition): Dexed runs 4 instances (synth_dexed's static tables must be read-only, no shared scratch), Synth_LXR has global state (`voiceSlots`, `activeParameters`, the FX bus: one task, or made per instance), Teensy Audio objects with static buffers. MDT-side gains: skip silent objects, split LXR (voices vs FX) and Dexed voices across threads to shrink the largest task. The Teensy keeps the single list.

### Update list in data flow order (done, 2026-11-26)
- **What changed (port only, `addon/teensyaudio/AudioStream.cpp`):** `connect()` / `disconnect()` set a dirty flag under the audio lock; `update_all()` (and audioprof's `UpdateAllProfiled()`) first calls `AudioStream::update_order()`, which re-sorts `first_update` / `next_update` if the flag is set. The sort runs on the audio core under the lock it holds anyway, so the sketch's core never sees a half-sorted list and a burst of connections (a new Dexed chain) costs one sort. New objects are appended to the list under the audio lock (`link_update()`; an `__disable_irq()` the caller already holds is kept, the lock flags don't count). All port builds use it (Circle, desktop, Android); MDT is unchanged.
- **Order:** a stable topological sort (Kahn, min-heap by creation order): of the objects whose inputs are all done, the one created first goes next. Objects without connections keep their place relative to each other, the result depends only on the graph and the creation order (re-sorting is idempotent). Outputs (i2s1, usb1, ...) need nothing special: `update()` only queues the blocks and the device takes them after `update_all()`; i2s1 now comes after the last mixer feeding it (position 327 of 334, was 123), the scope after its sources (319, was 10).
- **Cycles:** Tarjan's strongly connected components first. When no object is ready, of the objects whose open inputs all come from their own component (the cycle's inputs from outside are done), one where the signal enters the cycle (an input from outside it) goes first, the earliest created of those; its open inputs become the feedback connections (delivered one update later, as on the Teensy). In MDT that gives exactly the 3 feedback connections the creation order had: `delay_fx[0]` -> `delay_fb_mixer[0]`, `delay_fx[1]` -> `delay_fb_mixer[1]`, `global_delay_in_mixer[1]` -> `global_delay_in_mixer[0]`.
- **Backward connections:** 322 of 609 before, 3 after (the feedback ones), from `audioprof dump`.
- **Latency through the graph, note to output** (blocks of 2.9 ms; `audioprof trace` / `first`: the block each object's inputs and outputs first change, from an instrument's first changed output to i2s1's first changed input; 3 notes each via vmidi; the static count of backward connections on the shortest path to i2s1 agrees for all sources):

| instrument | before | after |
|---|---:|---:|
| ePiano, LXR drums | 0 | 0 |
| Dexed 1-4, MicroSynth 1-2, granular | 1 | 0 |
| Braids, Trio, Analog, Ambient Garden, synth drums, multisample preview (static count) | 1 | 0 |
| drum samples (`Drum[]`) | 3 (8.7 ms) | 0 |
| delay returns (`delay_mono2stereo`) | 2 | 0 |

- **Cost of the sort:** desktop (Threadripper 3960X, RelWithDebInfo) 334 objects, 609 connections: re-sorts at idle (`audioprof sort`, 200 times) median 23.6 µs, p90 30 µs, max 52 µs; the 3 sorts at boot (cold caches) 75-80 µs. Mostly cache misses walking the objects and their connection lists; static scratch (~130 KB BSS for up to 4096 objects, 16384 connections; above that the list keeps its order), no allocation. It lands in the block after a change (< 3 % of a block once, on the desktop); not measured on the Pi 4 or the S3 (expect a few times more).
- **Render cost unchanged:** idle, 25 s, 480-frame periods at 48 kHz, two runs each: objects 137.4 / 137.9 µs before, 141.1 / 137.1 µs after; update_all 146.9 / 147.3 vs 150.7 / 146.2 µs (noise).
- **Hook for a scheduler:** each object's `update_level` (0 without inputs, else 1 + the highest level of the objects feeding it, feedback excluded: objects of one level don't feed each other) and `update_order_generation` (+1 per sort) to re-partition when the order changed; `update_order_invalidate()` forces a sort.
- **Teensy:** the same latencies exist there (its core's `AudioStream` keeps the creation order), but that code is PJRC's core, not MDT; MDT could only create the run-time chains before the mixers they feed. Not done.
- **Test aids:** `audioprof trace | first | sort` (`core/hostaudioprof.cpp`, `core/hostcontrol.cpp`); the dump's header has `sort n= last_ns= max_ns= feedback=`.

### Rendering on several threads (first version, 2026-11-26)

The scheduler of the design sketch, in the port's `addon/teensyaudio/AudioStream.cpp` (`parallel_*`), on the data flow order above. Off by default: `--audio-threads N` / `$MDT_AUDIO_THREADS` (host builds), control command `audiothreads [N]` (threads, tasks, work items, objects in the tail, blocks, items the helpers rendered, mean ns per block of the parallel phase and of the tail).

- **Partition** (after each sort): an object without inputs starts a task, an object whose inputs all come from one task joins it; fed by several tasks or by the tail, an end of a feedback connection (both ends, so the cycle keeps its serial timing), or not `parallel_allowed()`: the serial tail, and everything it feeds. So no task needs another's output and the tail never feeds a task. MDT's graph: 90 tasks, 234 objects in the tail.
- **A block:** the tasks, bundled into work items of about total / (4 x threads) by their last per object times (longest first, every 64 blocks: 6..11 items), are claimed by tickets (one counter, the block's range in one word: a helper waking late gets nothing, never another block's work) by the audio thread and the helpers; the audio thread waits only for items a helper claimed. Then the tail in update order.
- **Locks:** during the parallel phase the render threads' `__disable_irq()` (the block pool) is a spin lock among them (`audio_parallel_begin()` / `_end()`, `teensyaudio_platform.h`); the audio lock stays with the audio thread, so the UI and the sequencer's timers wait as before. A block's `ref_count` needs none: a task's blocks are read in that task or by the tail. Other lock flags in a parallel `update()` are taken as the render lock (with a warning).
- **Helpers** (host, `platform_host.cpp`): threads started by the audio thread (they inherit its scheduling, SCHED_FIFO under JACK), spin 200 us after a wake (the next block of a period follows at once), then sleep on a futex. Circle: none yet (`platform_circle.cpp` returns 0).
- **Not in parallel yet** (`CHostAudio::SetThreads()`'s predicate, from the audit in `PLUGIN_PLAN.md`): PitchSamplePlayer (writable globals shared by the 21 players), AudioSynthBraids (one random state of all voices), AudioSynthAmbientGarden (writes a Braids mixer's gain); MDT fixes remove them from the list.
- **ThreadSanitizer** (a `-fsanitize=thread` host build, 4 threads, the playing load): between render threads only `memory_used_max` (fixed: under the lock). The other reports are the UI and MIDI threads writing parameters (`AudioMixer::gain()`, Dexed's and the ePiano's note-on, envelopes) while a render thread reads them: the same races as with the audio thread alone (the port renders on its own core; on the Teensy an interrupt), not new.
- **Measured** (desktop Threadripper 3960X, without the silence skipping, mean us per block, the load of the measurements above):

| | 1 thread | 2 | 3 | 4 |
|---|---|---|---|---|
| idle | 144 | 118 | 134 | 140 |
| playing | 213 | 167 (phase 47, tail 106) | 175 | 166 (phase 41, tail 112) |

  1.2x-1.3x: the tail is the limit (the shared mixers, delays, reverb, compressor, and the samples and Braids held there), and the threads on this CPU may sit on different core complexes (a cache line between them costs more than on the S3's shared L2). Next: the MDT fixes for the three types; the tail's independent branches (the two delays, the reverb) as a second parallel phase; the S3 numbers (`audioprof` gives the block time with threads; the per object times only with 1 thread).

### On the S3 (2026-11-26, package 2.0.13_git20261127-r100 of branch `s3-test`)

Measured by nura-builds: quantum 960 at 48 kHz, display on, PipeWire; B/Q of the MDT node in pw-top (mean of 4 s samples), 1.19 GHz without throttling (56-67 C); no crash.

- **Baseline** (rebase-mdt's r10, without silence skip, flow sort, threads): idle 0.73 (audioprof block 2.01 ms), the sequencer's pattern 0.69.
- **This package, the factory performance** (idle / sequencer pattern / play.py; play.py reached about 10 instruments there):

| threads | idle | pattern | play.py | block ms (idle / pattern / play.py) | phase / tail ms (play.py) |
|---|---|---|---|---|---|
| 1 | 0.22 | 0.42 | 0.69 | 0.58 / 1.06 / 1.84 | - |
| 2 | 0.25 | 0.40 | 0.49 | 0.67 / 1.01 / 1.32 | 0.31 / 0.67 |
| 3 | 0.25 | 0.36 | 0.44 | 0.67 / 0.95 / 1.19 | 0.26 / 0.67 |
| 4 | 0.24 | 0.36 | 0.44 | as 3 | 0.26 / 0.67 |

- **A performance with every instrument on its own channel**, chords every 0.25 s on the first K instruments (B/Q; N=1 K=15: 466 xruns, audible stuttering; all others 0):

| threads | K=1 | 2 | 4 | 8 | 15 |
|---|---|---|---|---|---|
| 1 | 0.50 | 0.55 | 0.56 | 0.79 | 1.24 |
| 2 | 0.35 | 0.39 | 0.42 | 0.55 | 0.75 |
| 3 | 0.35 | 0.36 | 0.43 | 0.49 | 0.61 |

- **Quantum 960 against 480** (2 threads, the user's performance with its sequencer stopped, display on; the K sweep above had the performance's pattern playing underneath, so its values are a bit higher): B/Q, ERR 0 in every window at both, 59-66 C without throttling:

| quantum | idle | K=1 | 4 | 8 | 15 |
|---|---|---|---|---|---|
| 960 | 0.17 | 0.35 | 0.40 | 0.53 | 0.69 |
| 480 | 0.25 | 0.36 | 0.41 | 0.53 | 0.81 |

  The old build had 33 xruns/min at 480; with 2 threads 480 (10 ms) runs clean up to 15 instruments. 480 costs more at idle (per period overhead, the helpers woken twice as often) and at the heaviest load.
- **Conclusions:** silence skip is the biggest win (idle 0.73 -> 0.22). Threads pay off while playing (heavy load 1.24 -> 0.75 with 2, 0.61 with 3: from overload to headroom); 3 threads from about 8 instruments; 4 bring nothing (PipeWire and the display need the 4th core). The tail (0.67 ms of a 2.9 ms block) is now the limit. A helper costs 8-11 % of a core idle (spinning), 13-22 % playing; at idle the threads cost more than they save (0.22 -> 0.25). Next: helpers only woken when the parallel work is worth it (idle: none), the MDT fixes for the three serial types, threads 2 as the S3's default.

### On the Pi (Circle, 2026-11-26): core 3 helps

- **The helper:** the timer service on core 3 (`arduino_timer_run()`) calls `audio_worker_poll()` every pass of its loop (it polls, no sleep); the first call registers the core, `audio_workers_start()` hands out the helper indices, a wake bumps a counter and sends an event (`platform_circle.cpp`). Only while core 3 runs audio work are its lock calls the render lock: its timer callbacks keep taking the audio lock and wait for the update as before. A timer callback or the 1 kHz encoder poll on core 3 may run up to one work item late (some 100 us). Core 2 (display, touch, hang monitor) doesn't help yet. Control command `audiothreads [N]` (as on the host; default 1).
- **No serial list any more:** the MDT fixes made the three types safe: PitchSamplePlayer's loop is per player (its globals were also a bug: every player used the last one's loop), Braids has a random state per oscillator. Ambient Garden still sets two mixer gains from its `update()` (aligned 32-bit stores: at worst the new gain applies a block later; the order of those objects is arbitrary since the flow sort anyway). The tail: 102 objects (was 234).
- **Measured** (Pi 4, the boot performance; `stats`: core 1's render time in % of the block): idle 5.8 % (1 thread) / 5.9 % (2); chords on all 16 MIDI channels every 0.25 s (`midiin`): 16.5-17.2 % / 14.2 % (phase 145 us, tail 410 us of 2902); no new underruns. 1.2x: the Pi has the headroom anyway; the tail (shared mixers, delays, reverb, compressor) is the limit, as on the S3.

### Audio threads: next steps (2026-11-30)

From the Galaxy S5 mini's profile (samsung-s5-mini session) and a review by the tulipcc session (AMYboard: ESP32-S3, two cores, voice parts split per block), in order of expected gain:

- **Done (branch `clock-calls`):** fewer `clock_gettime()` calls. On devices whose vDSO can't read the counter (the S5 mini: the Exynos MCT clocksource, CNTVOFF random per core) it is a ~900 ns system call, 6-7 % of MDT's samples there. The helpers' spin read it every pass, now every 256th; the per-object timing every 64th block (was 16th). Measured on the S5 mini (package r110 against r104; the user's performance, sequencer stopped, `play_k.py`, 2 threads, schedutil at 1.4 GHz): B/Q at quantum 960 idle 0.18 -> 0.18, K=8 0.58 -> 0.54, K=15 0.74 -> 0.67; at 480 idle 0.29 -> 0.27, K=15 0.82 (1 xrun) -> 0.74 (none): below the S3's r100 numbers. perf: the `clock_gettime()` path 6.5 % -> 3.3 % of MDT's samples, `mdt-audio1`'s kernel share 4.7 % -> 1.3 %, MDT's whole kernel share 17 % -> 14 % (left: the sketch thread's yields 6 %, the main thread 3.7 %).
- **Done (branch `overlap`, 2026-11-30): pipeline the tail against the next block's parallel phase** (design below, what was built and measured after it). While the audio thread runs block k's tail, the helpers render block k+1's tasks; per block about max(parallel, tail) instead of their sum (the tail, 0.67 ms of 2.9 on the S3, flattens 3-4 threads).
  - **Only inside a burst:** the tasks of block k+1 are rendered during `update_all()` for block k, so they see the MIDI / UI / sequencer events of before that point: an event arriving between the two calls lands a block (2.9 ms) later. Inside a burst (the blocks of one JACK / PipeWire period, rendered back to back in about a millisecond) that is noise; at a burst's end it would delay every event of the next 20 ms gap. So pre-render only when another block of the same period follows: `CHostAudio::Render()` / `RenderResampled()` know it (the frames still to render) and pass it to `AudioStream::update_all(bool more_follow)` (default false: Circle renders block by block in real time, Android / SDL as their callbacks tell). The first block of a burst renders its own tasks as today.
  - **Everything inside one `update_all()` under the audio lock:** the pre-rendered tasks finish before it returns, so no render thread runs while the UI / MIDI / timer threads hold the lock (the lock's guarantee stays).
  - **Double-buffered task-to-tail edges:** a connection from a task object into a tail object gets a pending slot (`AudioConnection::pending`, port header): while block k+1's tasks pre-render, their `transmit()` into a tail destination stores the block there (`ref_count` as for the input queue) instead of in the destination's `inputQueue`, which block k's tail is still reading. After block k's tail: pending -> `inputQueue` for those connections (a list built with the partition). Edges inside a task and from the tail are unchanged; no path leads from the tail back into a task (the partition guarantees it), so the semantics stay.
  - **The phase lock** covers the whole overlap: the tail's `allocate()` / `release()` run while helpers allocate (as in the parallel phase now).
  - **Graph changes between calls** (UI connects / disconnects, `dynamicConnections` deleted): before re-sorting, deliver or release the pending blocks; `~AudioConnection()` / `disconnect()` release a pending block.
  - **Test:** all host tests with 1, 2, 3 threads; a ThreadSanitizer run (the host build with `-fsanitize=thread`, the playing load) with no new races between render threads; `audioprof` block times (phase / tail / overlap) on the desktop, then the S3 / S5 mini (`audiothreads` reports the overlap's share); the output with steady input bit-identical between serial, parallel and pipelined (a `.sim` or a recording compared after the events settle).
  - **Built** (port only, `addon/teensyaudio/AudioStream.cpp`, `core/hostaudio.cpp`; MDT unchanged): `update_all(bool more_follow = false)`. `Render()` passes "frames still to render after this block", `RenderResampled()` "the period's last output frame lies beyond this block" (a misjudged last block only shifts that one block's event latency). With `more_follow` and the overlap on, `parallel_update()` publishes the next block's work items right after this block's tasks (or, if they were pre-rendered, at once), wakes the helpers, runs the tail on the audio thread, then claims what is left and waits; `parallel_deliver()` moves the pending blocks into the tail's inputs; the next call runs only its tail (and pre-renders again unless its block is the period's last). Circle passes `false` (no change there).
  - **Pending slots:** `AudioConnection::to_tail` / `pending`; the partition lists the task-to-tail connections (`par_edges`). `transmit()` on such a connection while a pre-render runs stores into `pending` (the first block wins, as for the input), `parallel_deliver()` puts it into the input or releases it when the input still holds a block the tail didn't take (`transmit()`'s rule: in the serial order the next tasks' transmit would find it full too). Each destination input has one connection, so the delivery order doesn't matter. Between calls no slot holds a block.
  - **Locks:** `audio_parallel_begin()` before the wake, `audio_parallel_end()` after the wait: the tail's `__disable_irq()` (and the other flags, with the warning) is the phase lock meanwhile; the audio lock stays with the audio thread throughout, so UI / MIDI / timers wait as before. No "Lock flag ... in the parallel phase" warning in any run (the tail's objects only use `__disable_irq()`). `receiveWritable()`'s copy now drops its reference through `release()` (locked) instead of `ref_count--`: a block a task object left in its input can be shared with the tail.
  - **Graph changes between calls:** the partition is redone when `update_order()` saw connections change (`update_graph_changes`, also when the sort keeps the order, so `par_edges` never holds a deleted connection). A pre-render made with the old partition is finished in update order, skipping the objects it already rendered (`AudioStream::pre_stamp` = the pre-render's serial); also when the threads drop to 1 (`RenderBlock()` then takes `update_all()`, not audioprof's per-object path). `disconnect()` (and so `~AudioConnection()`) releases a pending block and clears `to_tail`.
  - **A scheduler bug the overlap exposed:** `parallel_claim()` took a ticket from a counter, then read the block's range; a helper's last failing claim of one phase could take the first ticket of the next one when the audio thread published it right then: the item was lost and the audio thread waited forever (hung within a second with the pre-render published straight after the phase). Now one word holds the serial, the next item and the count, claimed by compare and swap. `audio_workers_wake()`'s function pointer is atomic (TSan).
  - **Switch and statistics:** `audiothreads [N] [overlap 0|1]` (host and Circle), `--audio-overlap 0|1` / `$MDT_AUDIO_OVERLAP`, default on; `audiothreads` adds `overlap= overlap_blocks=` (blocks whose tasks were pre-rendered) `overlap_ns=` (per such block: the audio thread finishing the next tasks after its tail). `tail_ns` counts all tails, `phase_ns` only the phases that ran (so it falls to ~30 % of its old value).
  - **Test aids:** `--null-period N[:RATE]` / `$MDT_NULL_PERIOD` (the null output renders device periods: bursts, as JACK; the host tests ran block by block before, `more_follow` never true); `--null-manual` with `audiostep N` (renders N periods at once, from the first block on, waits for the lock instead of skipping a block: the same blocks for the same events in every run).
  - **Tests:** `tests/host` 13/13 with `MDT_NULL_PERIOD=480:48000` and 1, 2, 3 threads, and with 3 threads block by block. Circle build (arduino, teensyaudio, synthdexed, app) compiles. In 480-frame periods at 48 kHz (3.45 blocks per period) 71 % of the blocks are pre-rendered.
  - **Bit identity:** `--null-manual`, `plugin select 0 J6`, a 5-note J6 chord and 4-note chords by vmidi on every MIDI channel the pristine performance answers deterministically (all but 10 drums and 11 granular / drum slices: those differ run to run already with 1 thread, random grains), all sent while the null output stands still, then 300 + 1000 periods (4684 blocks): the recordings of 1 thread, 3 threads without the overlap, 3 and 2 threads with it are identical in every sample, the onsets included (two 1-thread runs are identical too). So the delivery keeps the serial semantics; events landing during a burst are a block later with the overlap by design (not in this check).
  - **ThreadSanitizer** (3 threads, overlap on, 480-frame periods, J6 chord, `play.py`; 60 s, then 90 s after the fix; 70 % of the blocks pre-rendered): no race between the audio thread's tail and the helpers' pre-render. Between render threads only the wake's function pointer in the first run (made atomic; gone in the second). The rest are the known UI-vs-render reports (note-on / envelopes / granular voices / mixer gains from the sketch thread, the control thread reading the statistics). Switching threads and the overlap at run time was exercised in the non-TSan runs (measurements, `audiothreads N overlap 0|1`), not under TSan.
  - **Measured** (desktop Threadripper 3960X, RelWithDebInfo, headless, null output in 480-frame periods at 48 kHz, `audioprof start 480 48000`, 20 s windows, pristine card; playing = `play.py`; µs; 1 thread includes audioprof's per-object timing, ~9 µs per block):

| threads, overlap | idle block mean / max | idle period | playing block mean / max | playing period | playing phase / tail / overlap per block |
|---|---|---|---|---|---|
| 1 | 63 / 220 | 221 | 160 / 358 | 556 | - |
| 2, off | 70 / 1554 | 245 | 120 / 327 | 417 | 44 / 70 / - |
| 2, on | 55 / 255 | 193 | 93 / 741 | 323 | 14 / 69 / 7.5 |
| 3, off | 68 / 278 | 239 | 112 / 315 | 390 | 36 / 71 / - |
| 3, on | 57 / 201 | 202 | 93 / 1749 | 324 | 12 / 76 / 1.3 |

  Playing: 120 -> 93 µs with 2 threads (1.29x; 1.73x against 1 thread), the same with 3: the block is now the tail (70-76 µs) plus the period's first phase spread over its blocks; the helpers finish the next tasks within the tail (overlap_ns 1-8 µs). At idle 2 threads with the overlap are below 1 thread (55 vs 63 µs) instead of above. The max values are single desktop scheduling spikes (the helpers aren't real-time here). On the S3 (tail 0.67 of a 2.9 ms block, phase 0.26-0.31 ms at play.py) expect about the phase's 70 % off the block, more at quantum 960 (6.9 blocks per period: 86 % pre-rendered).
  - **Measured on the S5 mini** (package r111, 2026-11-30; the user's performance, sequencer stopped, `play_k.py`, schedutil 1.4 GHz, 25 s windows; B/Q, xruns): quantum 960: 2 threads without the overlap K=8 0.52, K=15 0.68 (as r110); with it 0.39, 0.53; 3 threads with it 0.34, 0.39. Quantum 480: 2 threads without 0.56, 0.79 (1 xrun); with it 0.45, 0.58; 3 threads with it 0.38, 0.42. No xruns with the overlap, no hangs while switching configurations live. The overlap takes 22-27 % off at K=15 with 2 threads, and on the A7 a third thread now pays off clearly (it didn't before the overlap, nor on the desktop): 3 threads look right as the S5 mini's (probably the S3's) default.
  - **Open:** measure on the S3 (`audiothreads` shows `overlap_blocks` / `overlap_ns`). The tail now bounds 2+ threads: next the tail's own branches (a second parallel phase) and the helpers spinning through the period (their 200 µs spin is longer than the tail on the desktop, maybe not on an A7). A task object that leaves an input untaken and later forwards that block (`transmit()` of a received block) would increment a `ref_count` the tail may decrement at the same time (no such object known; TSan saw none). The first block of a period still renders its own tasks (an event before it lands in it); a period's last block doesn't pre-render. Circle renders block by block (no bursts): no overlap there.
- **Helpers spin through the whole period, sleep at its end.** Today they spin 200 us after their work, shorter than the tail, so during a burst they may fall asleep at every block and pay a futex wake (tens of us on an A7, plus the scheduler and cpuidle exit) per block. Better: the audio thread publishes "period done" after the last block (helpers sleep at once), one futex wake at the period's start (7.5 times fewer at 960 frames). Spin by iteration count with a yield / wfe hint, calibrated once, with no clock read at all. Spinning also keeps schedutil's frequency up; consider `uclamp.min` (or the performance governor) for the audio threads, and check the cpuidle exit latency.
- **The block pool's lock:** in the parallel phase `__disable_irq()` is one spinlock among the render threads (`allocate()` / `release()`); replace it with per-thread free lists refilled from the global pool in batches. Its contention grows with the thread count: part of the flat 3-4-thread scaling?
- **A second parallel phase for the tail's independent branches** (the two delays and the reverb): cheap with spinning helpers (a barrier is a few us), but bounded by the largest branch (the reverb). Measure the branches first; after the pipelining, only if the tail still dominates.
- **Cache and affinity:** the ticket word and the done counter on separate 64-byte lines, per-thread scratch on its own lines; an affinity-friendly claim order (helper i starts claiming at offset i * items / threads, or claims from the other end) so the same core tends to render the same tasks (the voices' state stays in its L1). Pin the audio thread and the helpers to CPU1-3, SCHED_FIFO at one priority; CPU0 takes all IRQs on these Exynos parts.
- **A late helper:** today the audio thread waits for a claimed item without a bound. A deadline at the barrier (the item mixed as silence and counted, a leaky bucket dropping that task to serial if it keeps happening) would bound the cost of a preempted helper (an IRQ storm on its CPU, a page fault).
- **Keep:** the audio thread claims work too (it never only waits); mixers sum their inputs in a fixed order, so 1 and N threads give identical output (testable: a `.sim` comparing them, as tulipcc's CI does with split / serial / reversed / 2 threads plus TSan). A single work item stays on the audio thread (`par_ntasks > 1` already; also after bundling into items).
- **Whole-period tasks** (all blocks of a period per task, one barrier per period): fewer barriers, but queues on every connection and different dependency semantics; the pipelining gets most of the win with far less plumbing.

### Silent engines skip rendering (2026-11-26, MDT branch `silence-skip`)
Engines and stateless effects transmit no block while they are silent (the Teensy Audio convention: downstream mixers take a missing block as silence), on the Teensy as on the ports. Same setup and states as above (`audioprof`, idle = main menu; playing = Dexed 1 + 2, Trio 1, Analog 1, MicroSynth, ePiano, drum samples, granular, LXR kick / snare / hat, re-struck every 250 ms).
- **LXR drums** (Synth_LXR, `LXR_SKIP_SILENCE` in its `config.h`, on): a voice whose amp EG has ended renders nothing, only its parameter smoothers run on; after 1 s of silent output, with all voices silent, nothing held by the decimators, the FX bus without a tail (`FxBus_isSilent()`: off, ring modulator, compressor recovered, the delay line all zero; never with the distortion, it turns silence into DC), the limiter recovered and the DJ filter off, a block runs only the control part (EGs, LFOs, modulation, the ring modulator's carrier) and transmits nothing. Offline comparison of the engine (skip 0 / 1): bit-exact for the drum voices and every FX type, also across idle and resume; snare, cymbal and hi-hat only differ in their random numbers (the shared RNG is not called for silent voices).
- **Trio, Analog:** an idle voice sends no block (it sent zeros).
- **Dexed:** after 0.5 s of silent output without a live voice, no block; the LFO and a pending voice refresh run on (`Dexed::skipSamples()`).
- **ePiano:** `mdaEPiano::process()` without voices and with the treble filter at rest only advances the LFO (bit-exact); after 0.5 s of that, no block.
- **Braids** (`BRAIDS_SKIP_SILENCE` in MDT's `config.h`, on): a voice renders nothing while its envelope is idle; its oscillator keeps its state until the next note (free running shapes: another phase; resonating ones start from the state their release ended with).
- **Chorus** (`AudioEffectModulatedDelay(Stereo)`, Dexed and ePiano): a missing input block is processed as silence (before, it processed the static zero block in place: a write into read-only memory, which did not happen only because the inputs always sent blocks); once the delay line holds only zeros it transmits nothing; resume is sample-exact.
- **Panorama, mono to stereo:** without input they send silent blocks for `SILENCE_HOLD_BLOCKS` (0.5 s), then none, so that the Teensy filters and the Braids flanger after them (they keep their state while they get no block) are flushed first.
- **Checks:** recordings (`--record`) of 4 notes with 4 s gaps per engine, base against new, aligned per note: LXR, Analog, Trio (first notes) identical; ePiano identical with its chorus bypassed; Dexed, Braids and MicroSynth differ only as much as two runs of the old build do (free running chorus, flanger and oscillator phases). No new clicks at the onsets. `tests/host`, the Teensy build (both environments) and the Circle build pass.
- **µs per block** (desktop, 128 frames = 2902 µs):

| group | idle before | idle after | playing before | playing after |
|---|---:|---:|---:|---:|
| LXR drums | 27.6 | 1.0 | 26.4 | 8.3 |
| Trio + Analog (2 x 8 each) | 14.0 | 1.6 | 26.0 | 18.2 |
| Dexed chorus (4) | 8.3 | 0.5 | 8.1 | 4.3 |
| Dexed 1-4 | 4.8 | 0.6 | 34.7 | 31.2 |
| Braids (voices, bus, flanger) | 7.3 | 1.6 | 6.9 | 1.4 |
| ePiano + its chorus | 4.7 | 0.8 | 5.9 | 5.9 |
| MicroSynth 1 + 2 + bus | 5.2 | 2.0 | 9.1 | 8.3 |
| master, sidechain, final mixers | 17.6 | 5.6 | 17.3 | 12.5 |
| reverb + delay send mixers, Trio/Analog sum | 16.2 | 2.7 | 16.4 | 11.5 |
| **all objects** | **138.6** | **48.4** | **193.6** | **144.6** |
| period (480 frames) | 514 µs (5.1 %) | 205 µs (2.0 %) | 702 µs (7.0 %) | 534 µs (5.3 %) |

- **Left alone:** the plate reverb (7.9 µs), the multiband compressor (10.4 µs) and the master delays (6.8 µs) always run (they would need a tail check of their own); the Teensy Audio objects of MicroSynth, the sample players and granular (their envelopes already send no blocks when idle; the oscillators and noise of MicroSynth run on).

## Pitfalls
- **PSRAM:** `extmem_malloc` uses the normal heap. A 16 MB cap could mimic the Teensy's limit.
- **Hardware-only features** (I2C encoders, the MCP23017, the ADC) become stubs.
- **Timing:** x86 is much faster than the Pi's core 0; timing bugs may hide on the desktop.
