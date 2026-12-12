# MicroDexed-touch ports: Raspberry Pi (Circle), Linux desktop, Android

> **Experimental, work in progress.** Everything here changes quickly:
> layouts, build steps, file names, features. Expect rough edges, missing
> pieces and the occasional crash. It is shared so others can try it and give
> feedback, not as a release.

[MicroDexed-touch](https://codeberg.org/positionhigh/MicroDexed-touch) (MDT)
is a synthesizer and groovebox for the Teensy 4.1 (Dexed FM, ePiano,
MicroSynth, Braids, drums, samples, sequencer, live sequencer, ...). This
repository contains MDT itself, in `MicroDexed-touch/` with its history, and
runs the same MDT sources on other platforms:

| Platform | Status | What works |
|---|---|---|
| **Raspberry Pi 4** with [Zynthian V4](https://zynthian.org) hardware, bare metal ([Circle](https://github.com/rsta2/circle)) | runs, daily testing | display and touch (ZynScreen, MDT drawn at the native 480×320), encoders and S1–S4, audio (PCM5242), USB MIDI, SD card, netboot or SD boot |
| **Linux desktop** (SDL2, ALSA) | runs | window with mouse as touch, keys as encoders, audio, ALSA MIDI, Maschine Jam via hidraw, controller simulators and regression tests |
| **Android** (NDK, Android 10+) | runs on a Pixel 9 Pro, a Pixel 3 and a Pixel 2 (16:9 and wider screens) | full screen, touch, on-screen encoders and S1–S4, low-latency audio (AAudio), SD card image, USB MIDI (AMidi), Maschine Jam (USB HID) |
| **Teensy 4.1** (upstream hardware) | builds | the new features (below) compile for it; not yet tested on a real Teensy |

Controllers, written once in MDT so they work on every platform:
- **Native Instruments Komplete Kontrol M32** with the open
  [My Kontrol](https://github.com/Gori/my-kontrol) firmware: knob pages with
  names and values on the keyboard, instrument following, presets, transport,
  4D navigation (build flag `MY_KONTROL`).
- **Native Instruments Maschine Jam** as MDT's AKAI APC mini mk2: pads, scene
  and group buttons, touch strips as faders with LED bars (`MASCHINE_JAM`,
  needs `APC=2`).

The principle: features live in MDT (Teensy-compatible Arduino C++), the ports
only provide the platform underneath. See `port/MDT_FIRST_PLAN.md`.

## MicroDexed-touch in this repository

`MicroDexed-touch/` is MDT's own tree, a fork of upstream's: upstream's
history (from 2021) plus ours, in this repository since 2026-12-03 (before, it
was a submodule). The history is filtered: no release binaries (`release/`),
no PDF manuals or zip archives, no git-lfs, and of generated files over 1 MB
(e.g. `drumsamples.h`) only the current versions. So the commit ids differ
from upstream's; `port/MDT_COMMIT_MAP.txt` maps them. Firmware releases and the
manual are in [upstream's repository](https://codeberg.org/positionhigh/MicroDexed-touch).

Changes to MDT are commits of their own (not mixed with port changes), so
they can go upstream: `git format-patch --relative=MicroDexed-touch ... --
MicroDexed-touch/` makes patches for upstream's tree. MDT's branches from
the submodule time are kept in
[hjanetzek/MicroDexed-touch](https://github.com/hjanetzek/MicroDexed-touch).

## Getting the sources

```sh
git clone --recursive https://github.com/hjanetzek/mdt.git
```

MicroDexed-touch is part of the repository. The submodules are forks on port
branches:

| Submodule | Branch |
|---|---|
| `teensy-audio` | `circle` |
| `circle-stdlib` (with `libs/circle` on `mdt-ni`) | `master` |
| `arduino_midi_library` | upstream `master` |

`git submodule update --init --recursive` fetches them; circle-stdlib's own
submodules (newlib, mbedtls, ...) come with it.

## Building and running

> **All builds need [Universal Ctags](https://ctags.io)** (`ctags` with JSON
> output; packages `universal-ctags` or `ctags`, not Exuberant Ctags). It turns
> MDT's Arduino sketch into C++ (`port/tools/ino2cpp.py`); without it the build
> fails early. Check with `ctags --version` (it should say "Universal Ctags").

### Linux desktop (the easiest way to try)

Needs **Universal Ctags**, CMake, Ninja, a C++17 compiler (GCC or clang), SDL2,
zlib, ALSA, Python 3 (and a resampler for the SD content: sox, ffmpeg with
soxr, or scipy). Not Circle: the `circle-stdlib` submodule may be left out.

```sh
cd port
cmake -S host -B host/build -G Ninja && cmake --build host/build
tools/sdcontent.py host/sd                  # the SD card: a directory with MDT's SD content
host/build/mdt --sd host/sd                 # --help for the options and keys
```

The SD card is a plain directory: MDT saves its performances and settings
there, and files can be copied in and out directly (names are matched
case-insensitively, as on the FAT card).

Mouse = touch; arrows/wheel and Return = right encoder and push; PageUp/PageDown
and Escape = left encoder and push (back); F1–F4 = S1–S4. USB MIDI keyboards
are connected automatically through ALSA. `tests/host/run.sh` runs the
controller regression tests against a headless build.

### Android

Needs the Android SDK (NDK 30, build tools, a platform; default location
`~/Android/Sdk`), **Universal Ctags**, CMake, Ninja, Python 3, dosfstools,
mtools, a JDK.

```sh
cd port
tools/android-build.sh --install            # android/build/mdt.apk, installed with adb
```

Or open `port/android` in **Android Studio** (Gradle wraps the same CMake
build), or `cd port/android && ./gradlew installDebug`. Landscape only. The
margins beside the screen hold the two encoders (drag = turn, tap = push,
hold = long push) and S1–S4. USB MIDI devices and the Maschine Jam work over
USB OTG.

### Raspberry Pi 4 + Zynthian V4

Needs the AArch64 bare-metal toolchain (`aarch64-none-elf-`, Arm GNU
Toolchain 15.2 is used here), **Universal Ctags**, Python 3 and Circle via
circle-stdlib.

```sh
cd circle-stdlib
./configure -r 4 -p aarch64-none-elf- -o ARM_ALLOW_MULTI_CORE -o SAVE_VFP_REGS_ON_IRQ --kernel-max-size 32
make
make -C libs/circle/lib/usb && make -C libs/circle/addon/tftpfileserver
make -C libs/circle/boot                    # firmware, device tree, armstub
cd ../port
make -C addon/arduino && make -C addon/teensyaudio && make -C addon/synthdexed
make -C app/mdt                             # -> app/mdt/kernel8-rpi4.img
```

SD card (FAT32): the boot files from `circle-stdlib/libs/circle/boot`
(`start4.elf`, `fixup4.dat`, `bcm2711-rpi-4-b.dtb`, `armstub8-rpi4.bin`), the
kernel, MDT's SD content (`MicroDexed-touch/addon/SD/*`), and

```
# config.txt
arm_64bit=1
kernel_address=0x80000
initial_turbo=0
armstub=armstub8-rpi4.bin
kernel=kernel8-rpi4.img
max_framebuffers=2
enable_uart=1
hdmi_force_hotplug=1
```

with `sdcard=1` in `cmdline.txt` (and `loghost=A.B.C.D` to send the log to
`tools/syslog.py` on that computer). The development setup (netboot, syslog,
control port, `tools/sd-install.sh`) is described in `port/README.md`; copy
`port/devkit.conf.example` to `port/devkit.conf` and enter your addresses.

### Teensy 4.1

`MicroDexed-touch/` builds with PlatformIO as upstream does;
`port/tools/teensy-build.sh [-f "-D MY_KONTROL"]` compiles the usual
environments and prints the memory use.

## Layout

| Path | What |
|---|---|
| `MicroDexed-touch/` | MDT (with its history; see above): the features, including the controller support |
| `port/app/mdt`, `port/hal`, `port/addon`, `port/devkit` | the Circle port: kernel, Zynthian V4 drivers, Arduino and Teensy Audio layers |
| `port/host/` | the shared host core (`core/`) and the Linux front end (`linux/`) |
| `port/android/` | the Android front end (NDK, a small Java activity, Gradle project) |
| `port/tools/`, `port/tests/` | build scripts, controller simulators, regression tests |
| `port/*_PLAN.md` | plans and status notes, the most detailed documentation there is |

## License

The ports combine projects under their own licenses: MicroDexed-touch (GPL-3.0),
Circle (GPL-3.0), the Teensy Audio library (MIT), Synth_Dexed and others; see
each project. Report problems and ideas to the people behind this repository,
not to the upstream projects, unless they are clearly upstream bugs.
