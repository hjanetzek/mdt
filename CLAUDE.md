# MicroDexed-touch on Circle (Raspberry Pi 4, Zynthian V4) and Linux

MicroDexed-touch (MDT, a Teensy 4.1 synth) runs bare-metal on a Pi 4 with Zynthian V4 hardware (Circle) and as a Linux desktop program, from the same sources. Overall plan: `PORT_PLAN.md`; dev loop and setup: `port/README.md`.

## The main rule: features in MDT, ports as hosts

Plan: `port/MDT_FIRST_PLAN.md`.

- **Feature code goes in `MicroDexed-touch/`** (submodule, branch `useq`), as Arduino C++ that also builds on the Teensy. This covers controllers (My Kontrol, Maschine Jam), UI and sound. The test: if MDT on a Teensy would need the code to have the feature, it belongs in MDT.
- **The ports only provide the platform.** The Circle port (`port/app`, `port/hal`, `port/addon`) and the Linux build (`port/host`) implement the Teensy APIs MDT uses (Arduino core, USBHost_t36 `MIDIDevice` and HID, `ILI9341_t3n`, touch, SD, Audio), the board drivers (encoders, buttons, display, DAC) and the test tooling. Feature logic does not go there.
- **Feature code in MDT** uses only Teensy APIs: no Circle types, no `MDT_CIRCLE`, no `MDT_HOST`. Optional features get a flag in `config.h` (like `APC`). `MDT_CIRCLE` in MDT marks only renderer and platform hooks. `MDT_HOST` never appears in MDT.
- **Bug fixes the port finds** (64-bit addresses, undefined behaviour) are unconditional: no `#ifdef`.
- **Check the Teensy build:** MDT changes must compile for the Teensy: `port/tools/teensy-build.sh` (PlatformIO, about 40 s per environment).
- **Controllers:** My Kontrol is in MDT (`mykontrol.cpp` mapping, `mykontrol_protocol.cpp`, flag `MY_KONTROL`); external controllers navigate through `virtual_input.h` (turns, pushes, page jumps). The Maschine Jam is in MDT too (`maschine_jam.cpp` driver, `jam_control.cpp` workflows, flag `MASCHINE_JAM`; with `APC=2` its Step view is the APC pattern editor); the ports only pass its raw HID reports (Circle `port/app/mdt/mdtjam.cpp`, desktop `port/host/hosthid.cpp` with `vhid` and `tools/jam_sim.py`). Don't add new features to the port side; keep the `.sim` tests passing.

## Repositories

`MicroDexed-touch`, `teensy-audio`, `circle-stdlib` (with `libs/circle` on branch `mdt-ni`) and `arduino_midi_library` are submodules, each on its own port branch. `teensy-cores/` is an unversioned reference checkout (Circle itself is `circle-stdlib/libs/circle`). `ni-usb/` holds the My Kontrol firmware and protocol (`ni-usb/my-kontrol/docs/protocol.md`).

- **MDT is our own history on GitHub** (`github.com/hjanetzek/MicroDexed-touch`, since 2026-12-03): upstream's history filtered without release binaries, PDFs, zips and old versions of generated files over 1 MB, no git-lfs. Every commit hash differs from upstream's; `port/MDT_COMMIT_MAP.txt` maps the old (Codeberg) hashes to the new ones (parent commits before the switch record old hashes: they are on `codeberg.org/hjanetzek/MicroDexed-touch`, remote `codeberg`).
- **Upstream PRs go through `~/bastel/github/MicroDexed-touch`**, a clone of the Codeberg fork with upstream's history (remotes `origin` = Codeberg fork, `upstream` = positionhigh): replay our commits there (`git format-patch` here, `git am` there), as for `upstream-fixes` and `upstream-audio-lock`.
- **No patch files for MDT.** The branch history is the patch (`git -C MicroDexed-touch format-patch 37a27d80..useq`; 37a27d80 is upstream's Release 2.0.1, 1879220a in Codeberg's history).
- **MDT's history before upstream moved releases to git-lfs** (2026-11) is in `/home/jeff/bastel/mdt-pre-lfs-2026-11-09.bundle` (old `circle-port`, `main`, tags): parent commits before the replug point to submodule commits only found there (`git -C MicroDexed-touch fetch <bundle> circle-port:circle-port-pre-lfs`).
- **Commit at every milestone in every touched repo**, split by kind (bug fix / port hook / feature), so an upstream PR is a cherry-pick. Commit the submodule first, then the parent.
- **Don't push:** the submodule URLs point to upstream, and the forks are the user's call.

## Build and test

- **Desktop (fastest loop):** `cmake -S port/host -B port/host/build -G Ninja && cmake --build port/host/build` (CMake; the source lists are the Circle build's `*.mk`), then `port/host/build/mdt --help`. Needs SDL2, zlib and ALSA; `--sd port/host/sd.img` comes from `port/tools/mksdimage.sh`.
  - **Regression tests:** `port/tests/host/run.sh`. It runs `tests/host/*.sim` against a headless MDT on control port 5100.
  - **Controller simulators:** `port/tools/mykontrol_sim.py` acts as a virtual USB MIDI device over the control port (`vmidi`).
  - **Status and plan:** `port/LINUX_BUILD_PLAN.md`.
- **Pi:**
  - Toolchain: `toolchain/arm-gnu-toolchain-15.2.rel1-x86_64-aarch64-none-elf/bin` on `PATH`.
  - Build: `make -C port/app/mdt`.
  - Deploy: `port/tools/deploy.sh` (netboot; about 25 s reboot). `port/tools/bootmode.sh net|sd` switches netboot and SD boot; `port/tools/sd-install.sh` installs to the SD card.
  - Control: `port/tools/mdtctl.py` (UDP 5000).
  - Log: `python3 port/tools/syslog.py port/pi.log` (UDP 5514). Check whether one is already running before starting it.
  - Addresses (Pi, netboot directory, syslog host): `port/devkit.conf` (not in git; template `devkit.conf.example`), read by all tools. ssh `root@PI_HOST` only with the Zynthian OS card (password in `devkit.conf`). It is a dev device: any action on it or its SD card is allowed.
- **Android:** `port/tools/android-build.sh [ABI...] [--install]` -> `port/android/build/mdt.apk`, or Gradle / Android Studio (open `port/android`; `build.gradle.kts` wraps the same CMake build; keep both in step: SDK levels, sources) (SDK in `~/Android/Sdk`; emulator `Medium_Phone_API_37.0`, x86_64). Logs: `adb logcat -s mdt`. Control port inside the device: `adb shell "echo CMD | timeout 2 nc -u 127.0.0.1 5000"`. Plan: `port/ANDROID_PORT_PLAN.md`.
- **Parallel work and agents:** `port/tools/worktree.sh add NAME` (a worktree with submodule worktrees, no clones); tests there with `MDT_TEST_PORT=<other port>`; `remove NAME` when merged.
- **Develop a feature:** edit MDT, then the desktop build and `tests/host`, then the Teensy compile, then the Pi with the real hardware, then the Teensy hardware before upstream.

## Other plans

- `port/MYKONTROL_UPSTREAM_PLAN.md`: My Kontrol into MDT and upstream.
- `port/MASCHINE_JAM_PLAN.md`: the Jam as an APC mini mk2.
- `port/MASCHINE_JAM_WORKFLOW_PLAN.md`: Maschine workflows as a Jam-native control (reference: `port/MASCHINE_JAM_WORKFLOWS.md`).
- `port/NI_CONTROLLERS_PLAN.md`: NI controllers on the port.
- `port/UI_NATIVE_PLAN.md`: native 480×320 UI.
- `port/ESP32_DISPLAY_ANALYSIS.md`: whether MDT's ESP32 display mode is worth switching to.
- `port/LINUX_SPI_DISPLAY_PLAN.md`: the Teensy MDT display (ILI9341 + FT6206) on the Linux build from user space (spidev, gpiochip, i2c-dev), Odroid N2 first, then the Pi; wiring and the N2 dts patch.
- `port/ANDROID_PORT_PLAN.md`: a lean Android (NDK) port.
- `port/SAMPLE_MEMORY_PLAN.md`: more RAM for samples on the Pi (budget, high heap, MDT limits).
- `port/LXR_DRUMS_PLAN.md`: the LXR V2 drum synth as an MDT drum engine.
- `port/ENGINES_PLAN.md`: one table of the synth engines (built-in and plugin slots): a page assigning engines to MIDI channels, engines enabled or left out, several instances.
- `port/PER_VOICE_PLAN.md`: one heavy synth plugin on several cores: voice parts (begin / parts / mix, after AMYboard's API v6), packed into work items by cost; general scheduler improvements first (background: `port/MULTICORE_OSCAIRN_NOTES.md`).
- `port/PLUGIN_PLAN.md`: synth plugins compiled into MDT, selected into slots at runtime (instance state, code in flash, shared DSP kernels in RAM1).
  - Plugin sources, one evaluation each: `port/PLUGIN_PLAN_<SOURCE>.md` (`_OWL`: Rebel Technology OWL patches).
- `lv2/lxrdrums/PLAN.md`: MDT's LXR drum engine as an LV2 plugin for Zynthian on nura (postmarketOS armv7); `lv2/` is its own git repository (nested, ignored here via `.git/info/exclude`; commit there with `git -C lv2`): LV2 plugins of MDT engines, self-contained (engine sources copied in, nothing built from `MicroDexed-touch/`).
- `port/USEQ_REBASE_PLAN.md`: MDT onto upstream 2.0.13 (unified sequencer) in stages; what is replayed, what must be reimplemented.
- `port/LXR_PATTERN_CONVERTER.md`: LXR patterns, songs and kits as MDT performances (`tools/lxr2mdt.py`); what isn't converted yet.
- Target hardware: `port/hal/zynthian_v4/HARDWARE.md`.
