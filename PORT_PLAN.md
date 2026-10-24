# MicroDexed-touch → Circle (RPi4, Zynthian V4) — Port Plan

Status: analysis / plan, 2026-10-24. Nothing ported yet.

## 1. What is checked out

| Dir | What | Notes |
|---|---|---|
| `circle/` | Circle 51.1.1 (upstream) | Has I2S + PCM512x, FatFs, EMMC/SDHOST, USB MIDI host, USB MIDI gadget, MCP23017, ILI9341/ST7789, LVGL, syslog, TFTP, `CUserTimer`, multicore, watchdog. **No newlib/libstdc++**: that needs `circle-stdlib`, which isn't checked out yet. |
| `teensy-audio/` | PJRC Audio lib (upstream) | **`AudioStream.h/.cpp` is missing.** They live in the Teensy core (`cores/teensy4`), not in the Audio repo. 45 of the .cpp files touch iMXRT/Kinetis hardware (I/O objects). |
| `MicroDexed-touch/` | MDT 1.9.973 (fork of codeberg upstream) | Sketch is about 100k LOC in `MicroDexed-touch/` (UI.cpp alone is 31k), plus `third-party/` libs. |

Sizes that matter: `UI.cpp` 30.8k, `MicroDexed-touch.ino` 7.7k, `dexed_sd.cpp` 6.1k, `ui_mdtracker.cpp` 5.8k, `ui_liveseq_pianoroll.cpp` 5k, `touch.cpp` 2.7k, `midi_devices.cpp` 1.9k. `drumsamples.h` is 20 MB of source. It is only used in PROGMEM builds; PSRAM builds load samples from SD via `psramloader.cpp`.

## 2. Teensy/Arduino dependency inventory (from grep)

| API | Uses / files | Circle mapping | Effort |
|---|---|---|---|
| `FLASHMEM`/`PROGMEM`/`DMAMEM`/`EXTMEM`, `pgm_read_*`, `F()` | 2400 / 60 | empty macros in the compat header | trivial |
| `extmem_malloc` | 12 / 7 | `malloc` (RPi4 has GBs of RAM) | trivial |
| `millis/micros/delay/elapsedMillis` | ~250 / 30 | `CTimer::GetClockTicks64()`; `delay()` → `CTimer::SimpleMsDelay` (or yield to the scheduler) | S |
| `display.*` (3 backends: ILI9341_t3n, RA8875, espdisplay) | 5300 calls / 29 files, but only about 30 distinct methods | new 4th backend: Adafruit_GFX-style canvas → RGB565 framebuffer → physical display | **M–L** |
| `SD.*`, `File`, `SdFat` (MD_MIDIFile takes `SdFat*`) | 410 / 18 | `SD`/`File`/`SdFat` facade over Circle FatFs (`addon/fatfs`) on EMMC | M |
| `Wire.*` | 100 / 11 | `CI2CMaster` (bus 1) | S |
| `SPI.*` | 40 / 9 | only needed if the display is SPI (`CSPIMaster(DMA)`) | S–M |
| `Serial.*` (debug), `SerialN` (DIN MIDI) | 100 / 15 | debug → `CLogger`/syslog; MIDI → `CSerialDevice` @31250 | S |
| Arduino `MIDI` lib, `usbMIDI`, `USBHost_t36 MIDIDevice` | `midi_devices.cpp` | DIN: `CSerialDevice`; USB host: `CUSBMIDIDevice`; USB device: `CUSBMIDIGadget` (see risk R6) | M |
| `TeensyTimerTool` (`sequencer_timer`, `tickTimer`, arp/live one-shots) | 4 files | `CUserTimer` (µs IRQ) or a tick scheduler on the audio core | M, **critical** |
| `AudioNoInterrupts/AudioInterrupts` | 258 / many | lock shared with the audio thread (see §4) | S code, **critical** semantics |
| `arm_math` (CMSIS-DSP) | biquad df1 f32, q15↔float, sin/cos/sqrt, scale/offset/fill/add/copy/shift | small portable C subset (~200 LOC) or CMSIS-DSP built for A72 | S |
| `utility/dspinst.h` (Cortex-M4/M7 DSP intrinsics) | Audio lib + MDT effects | the `KINETISL` C fallbacks already exist; add a generic `#else` | S |
| `EEPROM`, `tempmonGetTemp`, `CrashReport`, `IMXRT*`, `DMAChannel`, `arm_dcache_*` | small | file-backed EEPROM, `CCPUThrottle::GetTemperature`, stubs | S |
| `LCDMenuLib2`, `ArduinoJson`, `Regexp`, `Bounce2`, `MD_REncoder` | — | portable C++; only need `Arduino.h` | trivial |
| STL (`vector`, `map`, `string`, `functional`, `random`, `unordered_*`) | 260 / 26 | **needs circle-stdlib** (newlib + libstdc++) | infra |

Teensy Audio classes MDT uses: Mixer (91), AnalyzePeak, EffectEnvelope, FilterBiquad, FilterStateVariable, WaveformSine, SynthWaveform(+Dc), EffectDelay, EffectFlange, EffectFade, Amplifier, RecordQueue, SynthNoisePink, PlayMemory, PlaySdWav, InputI2S/OutputI2S, ProcessorUsage, MemoryUsage. MDT also ships its own AudioStream objects: Dexed, EPiano, Braids, Granular, AmbientGarden, PlateReverb, ModulatedDelay, MultiBandCompressor, Dynamics, Gate, AutoPan, Panorama, Mono/Stereo, I2S_offline, and external libraries `effect_delay_ext8` and `TeensyVariablePlayback` (`AudioPlaySdResmp`). The variable-playback lib is **not** vendored in `third-party/`; it has to be fetched.

## 3. Work packages, ranked by effort and how critical they are

Effort: S ≈ ≤2 days, M ≈ 3–6 days, L ≈ 1–2+ weeks (focused work). "Critical" means it is on the path to the first sound, or it is a design decision that is expensive to change later.

| # | Work package | Effort | Critical? | Notes |
|---|---|---|---|---|
| WP0 | Toolchain + `circle-stdlib` (AArch64, RASPPI=4, STDLIB_SUPPORT=3), netboot + syslog dev loop | S–M | **yes, first** | No `aarch64-none-elf-gcc` installed on the host yet. |
| WP1 | **teensyaudio addon core**: port `AudioStream.h/.cpp` (block pool + refcount, `AudioConnection`, `update_all`, CPU/mem stats via `CTimer` ticks), generic `dspinst.h`, `arm_math` subset, Arduino-free headers | M | **yes** | Pure C++. Can be unit-tested on the Linux host first. |
| WP2 | **Audio I/O backend**: `AudioOutputI2S`/`AudioInputI2S` on `CI2SSoundBaseDevice` + PCM512x (ZynADAC is HifiBerry DAC+ADC Pro compatible: PCM5122 DAC, PCM1863 ADC); 44.1 kHz, 128-frame blocks; audio thread on core 1 | M | **yes, top risk** | Clocking: the Pi as I2S master with the PCM512x PLL locking on BCK (as MiniDexed does), or the codec as master with Circle in `bSlave` mode. ADC needs its own PCM186x I2C init; Circle has no driver for it. |
| WP3 | teensyaudio object subset (the ~20 listed above) compiled + I/O-less objects verified | S | no | Leave out `control_*`, pwm/dac/spdif/pt8211/serialflash/usb. |
| WP4 | **Arduino/Teensy compat layer** (`Arduino.h`, `elapsedMillis`, `Print`/`Stream`/`String`, `Wire`, `SPI`, `HardwareSerial`, `EEPROM`, `pins_arduino.h`, `TeensyTimerTool` facade) | M | **yes** | This is what gets 100k LOC compiling with minimal edits to MDT. Aim for "#ifdef CIRCLE" edits in MDT < ~200 lines. |
| WP5 | **Concurrency model**: `AudioNoInterrupts` → lock; sequencer timer + arp/live timers; MIDI input path | M | **yes** | See §4. Most hard-to-find bugs will come from here. |
| WP6 | Synth/FX engines building (Dexed has `__circle__` support already, EPiano, Braids, Granular, microsynth, drums/sampler, reverb, MBC…) | S–M | after WP1–3 | Mostly `#if TEENSYDUINO` guards around the AudioStream wrappers. Synth_Dexed has a NEON path for Circle. |
| WP7 | **Storage**: SD/File/SdFat facade over FatFs, `psramloader` (drum samples from SD), MIDI files, JSON configs, bank/voice browsing; drop `SECOND_SD` | M | yes, for usability | `dexed_sd.cpp` (6k LOC) is the main user. The facade must match Arduino SD semantics (openNextFile, isDirectory, name()). |
| WP8 | **Display backend** for the Zynthian V4 screen: canvas implementing the ~30 `display.*` methods + MDT fonts → framebuffer → panel | M–L | yes, for UI | The UI is 320×240 and coordinates are hardcoded. The panel is (TBC) 480×320 → scale ×1.5 or center. If the panel is SPI (ILI9486/ST7796-class) we need a DMA SPI driver with dirty-rect flushing; HDMI/DSI is easy via `CBcmFrameBuffer`. |
| WP9 | **Input**: Zynthian V4 encoders/switches (MCP23017 @I2C, INT lines) → MDT's ENC_L/ENC_R + buttons; touch controller → `touch.cpp` API | M | yes, for UI | MDT expects 2 encoders with push buttons, plus touch. V4 has 4 encoders + switches, so map 2 of them and leave the rest as extra shortcuts. Circle has `addon/gpio/mcp23017`. |
| WP10 | **MIDI**: DIN (ZynMIDI on PL011 UART, 31250 baud), USB host MIDI, optional USB device MIDI, MIDI clock in/out | M | medium | Rewrite of `midi_devices.cpp` transport glue. Callbacks feed the same handlers. |
| WP11 | Feature trimming / stubs: ESP display, RA8875, APC, MCP_CV, OLED/LED rings, I2C encoders, XIAO, USB audio out, SPDIF, board detection, system_tests | S–M | no | Pick one config (≈ `psram-capacitive`: GRANULAR, SMFPLAYER, DRUMS_FILTERS, GLOW) and add `CIRCLE_ZYNTHIAN_V4`. |
| WP12 | Perf + soak: NUM_DEXED, polyphony, CPU per block, FTZ/denormals, temperature/throttling, xrun counters | S–M | late | An A72 at 1.5 GHz is about 3–4× an M7 at 600 MHz, so there is headroom. |

Critical path: **WP0 → WP1 → WP2 → WP6 (Dexed only) = first note from MIDI.** In parallel: WP4 → full MDT links headless → WP8/WP9 → UI usable → WP7/WP5 → feature parity.

Rough total: about 8–12 focused weeks for a usable port. WP2, WP5 and WP8 carry most of the uncertainty.

## 4. Key design decisions (proposed)

1. **AArch64, RASPPI=4, circle-stdlib.** MDT needs libstdc++ and newlib (`snprintf` with float, `std::function`, `<random>`).
2. **Repo layout**: keep `circle/`, `teensy-audio/` and `MicroDexed-touch/` upstream-clean (or as forks) and add our own tree:
   ```
   port/
     addon/teensyaudio/   Circle-style addon (Makefile includes $(CIRCLEHOME)/Rules.mk), compiles ../../teensy-audio/*.cpp subset + our AudioStream + Circle I2S I/O
     addon/arduino/       Arduino/Teensy compat: Arduino.h, Wire, SPI, Serial, SD(FatFs), EEPROM, elapsedMillis, TeensyTimerTool facade
     hal/zynthian_v4/     display, encoders (MCP23017), touch, DIN-MIDI, codec init (PCM512x/PCM186x)
     app/                 kernel.cpp + Makefile that builds MDT sources with -DCIRCLE_ZYNTHIAN_V4
     host/                Linux build of addon + engines for unit/golden tests
     tools/               netboot setup, syslog listener, test-control client, audio analyzer
   ```
   This matches the "Teensy Audio as a Circle addon" idea without editing the upstream Circle tree, and it can be upstreamed later.
3. **Threading**: core 0 runs the UI loop, USB, network, FatFs and MIDI input. Core 1 runs the audio loop: `wait for free I2S buffer → lock → update_all() → unlock → write block`. `AudioNoInterrupts()` takes the audio lock (it must be a recursive/counting lock: MDT nests and unbalances these calls, so audit them). Sequencer ticks run either from a `CUserTimer` IRQ on core 0 under the same lock (closest to Teensy semantics) or on core 1 between blocks (≤2.9 ms jitter). Start with the IRQ approach.
   *Alternative for bring-up only*: single core, rendering inside the sound-device IRQ. This is simpler, but it blocks USB/ETH IRQs for about 1 ms per block.
4. **Display**: render MDT at its native 320×240 into an offscreen RGB565 buffer. A flush task copies dirty rects to the panel. The same buffer is used for **network screenshots**, which makes UI testing automatable.
5. **Drum samples**: use the PSRAM-style path (`drumsamples-empty.h` + `psramloader` from SD). Do not link the 20 MB header. Circle's `KERNEL_MAX_SIZE` is 2 MB by default.

## 5. Risks

| ID | Risk | Mitigation |
|---|---|---|
| R1 | ZynADAC clocking (master/slave, PLL), PCM186x ADC init missing in Circle | Bring up with a sine test kernel first. Read the codec register dump from the stock Zynthian OS (`i2cdump`) and replay it. MiniDexed + HifiBerry DAC+ is a known-good reference. |
| R2 | `AudioNoInterrupts` semantics on multicore → races or deadlocks (Teensy's sequencer ISR can already preempt `update_all`) | Counting lock, lock-hold-time instrumentation, a debug assert on long holds, soak tests. |
| R3 | Exact V4 display/touch/encoder hardware unknown here | Hardware discovery step (T0) on stock Zynthian OS. |
| R4 | Compile volume: 100k LOC with Teensy-isms | Compat headers first, `-include compat.h`, fix errors in bulk, and keep MDT diffs behind `#ifdef CIRCLE`. |
| R5 | Network chainboot (`sample/38-bootloader`) does **not** work for multicore apps | Use RPi4 EEPROM **TFTP netboot** plus a watchdog/UDP reboot instead of chainboot. |
| R6 | USB device MIDI (USB-C OTG gadget) at the same time as xHCI host on Pi4 | Treat it as optional. DIN + USB host first. |
| R7 | `TeensyVariablePlayback` not vendored | Fetch it, or stub `AudioPlaySdResmp` initially. |

## 6. Dev loop over Ethernet (so Claude can iterate on the device directly)

Host: `enp67s0` 192.168.178.90/24 (FritzBox LAN). `dnsmasq` is already installed.

1. **Netboot**: set the RPi4 EEPROM `BOOT_ORDER=0xf12` (network first, SD fallback). The host runs `dnsmasq` in **proxy-DHCP + TFTP** mode serving `start4.elf`, `fixup4.dat`, `config.txt`, `cmdline.txt`, `kernel8-rpi4.img` from `/srv/tftp/<serial>/`. `make && cp` = deploy. The SD card stays in. Its FAT partition holds MDT data (`/DEXED`, samples, configs), and the Zynthian OS on it remains a fallback for hardware discovery.
2. **Logs**: `CSysLogDaemon` → UDP 514 on the host (`tools/syslog.py` or rsyslog). UART0 is taken by DIN MIDI, so the network is the console.
3. **Reboot without touching it**: the app listens on a UDP control port (`reboot`) → `CBcmWatchdog::Restart()`. The watchdog is armed and petted by the UI loop, so hangs auto-reboot into the newest netboot image. Optional: a smart plug or USB relay for hard lockups.
4. **Test-control port** (UDP/TCP, debug builds only): inject MIDI bytes, encoder steps/clicks and touch x/y; read state, CPU %, audio memory and xrun counters; fetch a **screenshot** (PPM of the 320×240 canvas); stream the **post-mixer audio** (or the ADC loopback) to the host as raw PCM.

With 1–4 in place, edit → build → deploy → observe (logs, screenshots, audio analysis) runs from this machine without physical access.

## 7. Testing plan

### T0 — Hardware discovery (stock Zynthian OS, before any porting)
SSH into the device (`root@zynthian.local`). Record:
- `/boot/config.txt` overlays (or `/boot/firmware/config.txt`), `/zynthian/config/zynthian_envars.sh` (`ZYNTHIAN_WIRING_LAYOUT`, display config), `i2cdetect -y 1`, `i2cdump` of the codec (0x4c/0x4d) and ADC (0x4a), `cat /proc/device-tree/model`, `vcgencmd bootloader_config`, `aplay -l`, `dmesg | grep -i -E "spi|fb|touch|ads|ft5|ili|mcp"`.
- Exit criteria: display bus/controller, touch IC, encoder wiring (MCP23017 address + pin map + INT GPIO), MIDI UART GPIOs and codec clocking are all known. Write them into `port/hal/zynthian_v4/HARDWARE.md`.

### T1 — Host-side tests (no device; run on every change)
- `teensyaudio` core: block pool alloc/free/refcount (no leaks after N updates), `AudioConnection` connect/disconnect at runtime, update order, `AudioMemoryUsageMax`.
- `dspinst.h` generic implementations vs reference math (randomized, bit-exact vs a 64-bit reference).
- `arm_math` subset vs double-precision reference (biquad response, q15 conversions).
- Golden renders: sine / mixer / biquad / envelope graphs, and Dexed playing fixed notes with factory voice 0 → WAV. Assert RMS, peak, fundamental frequency, no NaN/denormal storms, no clipping. Keep the WAVs as regression baselines.
- Later: headless MDT "simulator" build (same compat layer, framebuffer → PNG) to catch UI regressions without hardware.

### T2 — Device smoke kernels (one tiny Circle app each, netbooted)
| Test | Pass criteria |
|---|---|
| T2.1 netboot + syslog + UDP reboot | boots in under 10 s, log visible, 20 reboot cycles clean |
| T2.2 I2C scan | expected addresses (codec, ADC, MCP23017, touch) present |
| T2.3 I2S sine 1 kHz L / 2 kHz R via teensyaudio graph | loopback cable (line out → line in) captured via ADC or the Zynthian OS reference: freq ±0.1 %, THD < 0.1 %, zero dropouts over 10 min (xrun counter = 0) |
| T2.4 audio core load | `update_all` time per block logged; less than 30 % of 2.9 ms with 1 Dexed instance at 16 voices |
| T2.5 encoders/switches | each detent and press is logged with the correct ID and direction; no missed steps at fast spin |
| T2.6 display | test pattern + text; screenshot via the control port matches the panel; full redraw time measured |
| T2.7 touch | corner taps map to ±3 px of the 320×240 UI coordinates |
| T2.8 DIN MIDI | MIDI out → in loopback cable: 1000 messages, 0 lost/corrupted; USB-MIDI keyboard note events logged |
| T2.9 FatFs | list MDT SD tree, read a voice bank, write/read/delete a file, timing |

### T3 — Integration (full MDT app, driven through the test-control port)
Scripted via `tools/mdtctl.py` (inject → wait → assert):
1. Boot to the main screen: screenshot matches the baseline; no errors in the log; boot time under 15 s.
2. Each instrument (Dexed 1/2, EPiano, Braids, MicroSynth, drums, granular): note-on via injected MIDI → streamed audio is non-silent, pitch correct, released to silence after note-off.
3. Voice/bank load from SD via encoder navigation → the voice name on screen matches the file; audio timbre changes (spectral diff).
4. Effects: reverb/delay/chorus on/off → measurable tail/spectrum change, no dropouts.
5. Sequencer at 120 BPM, 4 tracks, 5 min: MIDI clock out jitter (measured on DIN loopback with host timestamps or on-device µs timestamps) under 0.5 ms; no stuck notes.
6. Save/load performance round trip → identical parameter dump.
7. Stress: fast encoder spinning + touch spam + sequencer + all engines → no deadlock, no xruns, `AudioMemoryUsageMax` stable.

### T4 — Soak
12 h with the sequencer playing a song plus periodic UI automation. Track xruns, heap usage (no growth), CPU temp/throttle and watchdog resets (must be 0).

## 8. Milestones
- **M0** dev loop works (T0, T2.1, T2.2)
- **M1** first sound: teensyaudio + I2S sine (T1 core, T2.3, T2.4)
- **M2** Dexed plays from DIN/USB MIDI, headless (T2.8 + T3.2 for Dexed)
- **M3** full MDT links and boots headless, controlled via the control port (T3.1 without a panel, screenshots from the canvas)
- **M4** display + touch + encoders (T2.5–T2.7, T3.1, T3.3)
- **M5** storage, sequencer, all engines (T3 complete)
- **M6** soak + perf tuning (T4)

## 9. Needed from the user
- Connect the Pi via Ethernet, ideally still booting stock Zynthian OS for T0. Give its IP or confirm `zynthian.local`.
- Optional but valuable: a 3.5 mm line-out → line-in loopback cable, a DIN MIDI cable out → in, a USB-MIDI keyboard, and a smart plug/relay for remote power cycling.
- OK to change the RPi4 bootloader EEPROM boot order (network first). This is reversible.
