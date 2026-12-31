# MDT → Circle port: dev loop

Plan: `../PORT_PLAN.md`. Target hardware: `hal/zynthian_v4/HARDWARE.md`.

Features are developed in MicroDexed-touch, the ports only provide the platform: `MDT_FIRST_PLAN.md`. MDT changes are commits on its `circle-port` branch, no patch files (`git -C ../MicroDexed-touch format-patch` when needed).

## One-time setup (done 2026-10-24)
- **Universal Ctags** (`ctags --output-format=json`) for every build: `tools/ino2cpp.py` converts the sketch with it.
- MDT is the directory `MicroDexed-touch/` (its history merged in, 2026-12-03; a submodule before). Submodules: `teensy-audio` (branch `circle`), `circle-stdlib` (with `libs/circle` on branch `mdt-ni`), `arduino_midi_library`, the first two on forks (`.gitmodules`). `git clone --recursive git@github.com:hjanetzek/mdt.git`. `teensy-cores/` stays an unversioned reference checkout (Circle itself is `circle-stdlib/libs/circle`).
- Toolchain: `../toolchain/arm-gnu-toolchain-15.2.rel1-x86_64-aarch64-none-elf/bin` (add to `PATH`)
- `../circle-stdlib` (same Circle 51.1.1 as `../circle`), configured with
  `./configure -r 4 -p aarch64-none-elf- -o ARM_ALLOW_MULTI_CORE -o SAVE_VFP_REGS_ON_IRQ --kernel-max-size 32`
  (unpatched; the audio path does not use Circle's sound classes).
  Build `make -C ../circle-stdlib/libs/circle/addon/tftpfileserver` once (for `sdupdate`).
- `../teensy-audio`: branch `circle` = `patches/teensy-audio-generic-dsp.patch`.
- `../circle-stdlib/libs/circle`: branch `mdt-ni` = `patches/circle-nicontrol.patch`: `CUSBDeviceFactory::RegisterFactory()` (USB driver factories from outside Circle; the port's Jam transport `app/mdt/mdtjam.cpp` uses it) and `addon/nicontrol` (NI controllers for other Circle projects; MDT no longer links it: My Kontrol and the Jam are MDT's own). Build `make -C ../circle-stdlib/libs/circle/lib/usb`.
- Pi EEPROM (bootloader 2022-03-10): `DHCP_TIMEOUT=20000`, boot order set remotely with `tools/eeprom-update.sh net|sd` (`0xf12` network first for development, `0xf21` SD first for standalone; an update from the SD card through `recovery.bin`, needs a running MDT kernel with `sdupdate=1`, takes effect at the next reboot). The original config is in `/root/bootconf.orig.txt` on the Zynthian SD.
- `devkit.conf` (from `devkit.conf.example`, not in git): the Pi's address, serial (netboot directory) and MAC, this host's interface, network and syslog address. The shell tools (`tools/devkit.sh`) and the Python tools (`tools/devkit.py`, default `--host`) read it; `MDT_<NAME>` in the environment overrides a value. The Pi sends its syslog to `loghost=A.B.C.D` from its `cmdline.txt` (none: no syslog); screenshots, audio captures and control replies go to whoever asked.
- Host: `sudo tools/netboot/host-setup.sh` (ufw) and `sudo tools/netboot/start.sh` (dnsmasq proxy-DHCP + TFTP, unit `mdt-netboot`; `netboot/dnsmasq.conf` is generated from `tools/netboot/dnsmasq.conf.in`). It only answers the Pi's MAC.
- Analysis venv: `python3 -m venv .venv && .venv/bin/pip install numpy`

## Loop
Circle builds put objects and dependency files into `build/circle/<component>/` (`circle-build.mk`); libraries and kernel images stay in the component's directory. `make clean` removes both.
```sh
export PATH=$PWD/../toolchain/arm-gnu-toolchain-15.2.rel1-x86_64-aarch64-none-elf/bin:$PATH
python3 tools/syslog.py pi.log &             # Pi log, UDP 5514
make -C addon/teensyaudio && make -C tests/device/t23_audio
tools/deploy.sh tests/device/t23_audio/kernel8-rpi4.img   # copy to TFTP + reboot (~25 s)
tools/mdtctl.py ping | uptime | reboot | hang | panic | <app commands>
.venv/bin/python tools/audiotest.py          # loopback capture + analysis (cable out -> in)
```
- Pushing: `tools/push-all.sh [-n]` pushes the current branch of each repository (submodules first, then this one) to `origin`, if that is one of your forks (`FORK_OWNER` in `devkit.conf`); others are skipped, as are branches behind their remote. `-n`: what would be pushed.
- Parallel work (agents, a second feature): `tools/worktree.sh add NAME [BASE]` makes `.claude/worktrees/NAME` on branch NAME (from BASE, default `main`; MDT is part of it), the submodules and `circle-stdlib/libs/circle` detached at the recorded commits, all as worktrees of the main checkout's repos (commits land there; about 200 MB plus builds). Build there in its own `port/host/build`; tests on another control port: `MDT_TEST_PORT=5120 port/tests/host/run.sh`. `tools/worktree.sh remove NAME` (refuses with uncommitted changes; the branches stay), `list`.
- If `start.sh` is not running, the Pi falls back to the SD card after about 20 s. That is now the MDT card (see below); the Zynthian OS card is kept for EEPROM changes (`ssh root@PI_HOST`).

## Android build (`android/`, in progress)
Plan and status: `ANDROID_PORT_PLAN.md`. Needs the Android SDK (`~/Android/Sdk`: NDK, build tools, a platform) and CMake, Ninja, zip, Java (apksigner).
```sh
tools/android-build.sh [arm64-v8a x86_64] [--install] [--symbols]   # -> android/build/mdt.apk
# release signature: MDT_KEYSTORE=... MDT_KEY_ALIAS=... MDT_KEYSTORE_PASS=... tools/android-build.sh
(cd android && ./gradlew assembleDebug)                  # the same with Gradle -> android/build/gradle/outputs/apk
```
Android Studio: open `port/android` (Gradle: `android/build.gradle.kts` wraps the same `CMakeLists.txt`, Java, resources and manifest; generated icon and SD image by a Gradle task). `tools/android-build.sh` needs no Gradle.
```sh
adb logcat -s mdt                                        # MDT's log
adb shell "echo mdtstats | timeout 2 nc -u 127.0.0.1 5000"   # control port in the device
```

## Linux desktop build (`host/`, in progress)
Plan and status: `LINUX_BUILD_PLAN.md`. CMake (`host/CMakeLists.txt`, shared part `host/core/HostCore.cmake`; the source lists are the Circle build's `*.mk`). Needs CMake, Ninja, SDL2, zlib, ALSA; not Circle (circle-stdlib may be missing). The SD card is a directory (`--sd DIR`, `host/core/sd_posix.cpp`: names case-insensitive as on FAT; without `--sd`: no card); `tools/sdcontent.py` makes it from `MicroDexed-touch/addon/SD` (it replaces DIR: not over a card in use).
```sh
cmake -S host -B host/build -G Ninja && cmake --build host/build   # -> host/build/mdt
cmake -S host -B host/build-clang -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang
tools/sdcontent.py host/sd                      # the SD card: MicroDexed-touch/addon/SD, every WAV at 48 kHz
cmake -S host -B host/build-44k -G Ninja -DMDT_SAMPLE_RATE=44100 && cmake --build host/build-44k   # the Teensy's rate
tools/sdcontent.py --rate 44100 host/sd-44k     # ... and its SD content (cp -r MicroDexed-touch/addon/SD: unchanged)
host/build/mdt --sd host/sd [--scale 3]         # window; --headless: no window
host/build/mdt --sd host/sd --controls          # on-screen encoders and S1-S4 beside the canvas
host/build/mdt --sd host/sd --rotate 90         # drawn rotated (portrait panel, kmsdrm); also MDT_ROTATE=90
cmake -S host -B host/build-asan -G Ninja -DSANITIZE=ON && cmake --build host/build-asan   # ASan + UBSan
tests/host/run.sh                               # controller tests (MDT=host/build-clang/mdt: another binary)
host/build/mdt --headless --sd host/sd &        # no window; control port 127.0.0.1:5000
.venv/bin/python tools/uiwalk.py OUTDIR --host 127.0.0.1   # every page, as on the Pi
tools/mdtctl.py --host 127.0.0.1 quit
```
Bazz (a private build only): `cmake -S host -B host/build-bazz -G Ninja -DMDT_BAZZ_DIR=<amyx-bazzline checkout>` adds the synth plugin Bazz, compiled from that checkout (Android: `MDT_BAZZ_DIR=<dir> tools/android-build.sh`, Circle: `make MDT_BAZZ_DIR=<dir>`; tests: `tests/host/bazz.sh`). Its voice is LXR02 Open-Source code, **non-commercial**, which conflicts with GPL-3 distribution: a binary built with `MDT_BAZZ_DIR` is for private use only and must not be distributed, released or packaged (`PLUGIN_PLAN_BAZZ.md`; `ci/` and `packaging/` refuse it).

Sample rate: the ports (Circle, desktop, Android, the Alpine package) run at 48 kHz, the Teensy at 44.1 kHz (its I2S is fixed; `sample_rate.h` in MDT keeps 44100 for it). One place: `sample-rate.mk` (`PORT_SAMPLE_RATE`), read by `circle-build.mk` (all Circle components; `make MDT_SAMPLE_RATE=44100` for another, a clean build), `host/core/HostCore.cmake` (`-DMDT_SAMPLE_RATE=N`, the CMake cache keeps it), `tools/sdcontent.py`, `tools/android-build.sh` (`MDT_SAMPLE_RATE=N` in the environment) and the APKBUILD; every build passes `-DMDT_SAMPLE_RATE` and `-DAUDIO_SAMPLE_RATE_EXACT` (the third-party engines' TUs see only the define). The SD content has to match the build: MDT plays any WAV file at its rate, so 44.1 kHz samples play 1.5 semitones sharp at 48 kHz. `sdcontent.py` (the desktop's directory) and `mksdimage.sh` (images) resample to the ports' rate by default (`--rate N` for another build; `mdt --help` names the binary's rate), the tests (`tests/host/pristine.sh`) make `tests/host/build/pristine-RATE/` from the binary's rate (each test runs on a copy), Android's `tools/android-sdimage.sh` and the APKBUILD (sox) resample at build time; the package's launcher brings the samples of a card at another rate to the package's rate once (`SD.rate`). On the Pi the DAC switches to its 24.576 MHz oscillator (`hal/zynthian_v4/zynadac.cpp`).

Keys: mouse = touch; wheel, arrows = right encoder; Return/Space = right push (hold: long push); PageUp/PageDown = left encoder; Escape/Backspace = left push (back); F1–F4 = S1–S4; F12 = screenshot (Shift+F12: the window with the controls). On-screen controls (`--controls`, default with a touch screen, `--no-controls`): the Android build's encoder strips and S1–S4 in the margins (left: L, S1, S2; right: R, S3, S4; drag = turn, tap = push, hold = long push), for the mouse and fingers; the window keeps its aspect ratio, the canvas centred. The mouse cursor is hidden with a touch screen or on kmsdrm (`--cursor`, `--no-cursor`). Audio goes to JACK if a server runs (client `microdexed-touch`, `out_l`/`out_r` connected to the playback ports; `--jack-connect none|L,R`), else to the default SDL2 device (`--audio-driver auto|jack|sdl|none`, `--no-audio`, `--audio-buffer N`, `--record FILE.wav`); built with JACK when pkg-config finds `jack`. JACK MIDI: ports `midi_in` / `midi_out` on the same client (`--jack-midi on|in|off`, `--jack-midi-connect auto|none|PORTS`, default none; LINUX_BUILD_PLAN.md "JACK MIDI"): a NetJACK2 slave's `system:midi_capture_N` connects with `auto` (it is a physical port), so no a2jmidid is needed. After `setup()` MDT locks its memory, so the audio thread takes no page faults: `mlockall()` with an unlimited `RLIMIT_MEMLOCK`, else `mlock()` of its own memory (binary, PSRAM, audio stacks) as far as the limit allows; the log (`memlock`) says what; `--no-mlock` or `MDT_MLOCK=0` turn it off (`LINUX_BUILD_PLAN.md`, "Memory locking").

**Dev loop on an aarch64 device (ODROID N2 / Pixel 3, Alpine edge musl), without the builder VM** (first used 2026-12-12 for `jack-midi`; the N2's binary runs unchanged on the Pixel):
```sh
# sources to the N2, no push: the branch plus the submodules at the commits it records
git -C ~/bastel/cynthian archive --prefix=mdt/ BRANCH | ssh jeff@odroid-n2 'tar xf - -C ~'
for s in teensy-audio arduino_midi_library; do                     # no circle-stdlib: the host build doesn't use Circle
  c=$(git -C ~/bastel/cynthian ls-tree BRANCH $s | awk '{print $3}')
  git -C ~/bastel/cynthian/$s archive --prefix=mdt/$s/ $c | ssh jeff@odroid-n2 'tar xf - -C ~'
done
# on the N2, once: apk add cmake samurai build-base python3 ctags sdl2-dev alsa-lib-dev jack-dev libdrm-dev zlib-dev linux-headers
cmake -S port/host -B port/host/build -G Ninja -DCMAKE_BUILD_TYPE=Release [-DMDT_AUDIO_BLOCK_SAMPLES=64] && cmake --build port/host/build   # about 5 min from scratch
# run it beside the package: the wrapper /usr/bin/microdexed-touch honours MDT_BIN (the packaged binary stays the fallback)
scp port/host/build/mdt pixel3:mdt-dev/mdt && MDT_BIN=$HOME/mdt-dev/mdt microdexed-touch ...   # on the Pixel also LD_LIBRARY_PATH=~/jack2/usr/lib
```

**A Zynthian V4 kit under Linux** (Pi 4, Arch Linux ARM; `LINUX_BUILD_PLAN.md`, "A Zynthian V4 kit under Linux"): the kit's encoders and S1..S4 as on the Circle build, the ZynScreen through fbtft, its touch through the kernel's ads7846:
```sh
# overlays: dtparam=i2c_arm=on, dtoverlay=piscreen2r-notouch,rotate=270, dtoverlay=piscreen2r-backlight,
#   dtoverlay=ads7846,speed=2000000,cs=1,penirq=17,penirq_pull=2,swapxy=1,xohms=100,pmax=255
# groups: i2c gpio video input audio; build deps: cmake ninja gcc sdl2 alsa-lib jack2 libdrm libgpiod zlib
port/host/build/mdt --sd SD --display fb --touch /dev/input/event1:flip-x:flip-y \
    --input zynthian --audio-driver jack
```
`--input zynthian[:i2c=/dev/i2c-1,addr=0x20,chip=gpiochipN,int=27:4|none]`: the MCP23017 over i2c-dev, read after its INTA/INTB edges (libgpiod), else polled; control command `board`.

MIDI: ALSA hardware clients are connected automatically (others: `--midi-connect NAME`, or `aconnect X MicroDexed-touch:in`; `--midi-connect none`: none automatically, only what `aconnect` or the client itself connects, e.g. VMPK); each client is a USB MIDI device for the sketch, its ports are the cables. Controllers without the hardware:
```sh
python3 tools/mykontrol_sim.py                  # a simulated M32 with My Kontrol firmware (interactive)
tests/host/run.sh                               # controller regression tests (tests/host/*.sim)
```

## Standalone (SD boot)
```sh
tools/sd-install.sh [kernel.img]             # boot files + kernel to the Pi's SD, over the network (~45 s)
tools/sd-install.sh --mount DIR [kernel.img] # the same, to a card mounted on this host
tools/bootmode.sh [net|sd] [--reboot]        # boot from TFTP or from the SD card; no argument: show the mode
tools/eeprom-update.sh sd|net                # EEPROM boot order: SD first (fast standalone boot) or network first
tools/mdtctl.py bootmode | boottime          # 1 SD, 2 network; kernel/setup/loop times
```
- With network first, an SD boot waits for the failed network try (about 50 s in all), and afterwards the Pi's Ethernet sends duplicate frames (TFTP installs stall). With `eeprom-update.sh sd` the Pi boots from the card directly and the network is fine; switch back with `eeprom-update.sh net` for netboot (`bootmode.sh` then has no effect while SD comes first).
- The network install needs a running MDT kernel with `sdupdate=1` on its cmdline. That option starts a TFTP server that writes to the card (Circle's `CTFTPFatFsFileServer`); the control port adds `sdmv FROM TO`, `sdrm PATH` and `sdmkdir PATH`. Files are uploaded as `NAME.new` and renamed at the end. Anyone on the LAN can write the card, which is fine for a dev device.
- The boot files, `config.txt` and `cmdline.txt` (`loglevel=4 sdcard=1 sdupdate=1 loghost=...`) are copied from `netboot/tftp/PI_SERIAL/`, which is not in git.
- `bootmode.sh sd` renames that directory to `PI_SERIAL.sd`. The bootloader's TFTP requests then fail and it boots from the card (~37 s to `setup()`). `deploy.sh` refuses to run in this mode.
- Writing the card causes audio underruns (about 90 during an install), like the SD-loading dropouts.
- `devkit/netdebug.*` and `devkit/crashlog.*` (link both into every kernel):
  - syslog, the UDP control port 5000, and a 10 s hardware watchdog. Call `CNetDebug::StartWatchdog()` first in `Initialize()` and `Alive()` in the main loop.
  - **crash log**: on a panic, assert or exception, the log ring is saved below `MEM_KERNEL_END` and the Pi reboots at once. The next boot sends it as `>>> ...` lines. Run `CCrashLog::MonitorRun()` on a spare core (2) to also catch hangs, i.e. a stalled `Alive()` heartbeat for 4 s.
  - The syslog daemon only runs when the main task yields, so a hang before the first `Sleep()` shows nothing live. Use `CHECKPOINT()` (log + 200 ms sleep) during bring-up.
- With no HDMI attached, `CScreenDevice::Initialize()` fails, so the log falls back to `CNullDevice`.
- **Changing Circle headers** (e.g. `dmasoundbuffers.h`): `make clean` the addon and kernels too. Make does not track headers across libraries, and a stale class layout corrupts memory silently.

## LXR kit banks (LXR_DRUMS)
The LXR Drums' kits are in banks on the SD card: one folder per bank in `/LXRKITS`, laid out like an LXR project folder (`NN-NAME.snd`); `/LXRKITS` itself is the user bank. MDT finds the banks at boot and when Load/Save > LXR Kits opens. `tools/lxrkits.py` makes banks from LXR project folders (`PROJxx`; the `.SND` files, placeholder "Initkit" kits and kits the bank has already are left out) and installs them:
```sh
F="../tmp/lxr/LXR_factory_SD_image_06.07/LXR factory SD image 06.07"
B="FACTORY=$F/PROJ00,$F/PROJ01,$F/PROJ02,$F/PROJ03,$F/PROJ04,$F/PROJ05"
U="HRTLUNTZ=../tmp/lxr/HRTL_LXR_UNTZ_KITS/PROJ00"
D="HRTLDLC=../tmp/lxr/Hrtl_LXR-02_DLC/Hrtl LXR-02 DLC/ProjectFiles/DLCkits (kits only)"
tools/lxrkits.py "$B" "$U" "$D" --out host/sd        # into the desktop card (a directory): DIR/LXRKITS/BANK
tools/lxrkits.py "$B" "$U" "$D" --image IMG           # into a card image (mtools)
tools/lxrkits.py "$B" "$U" "$D" --pi                  # onto the Pi's card (TFTP, sdupdate=1; ~10 s)
```
- The first folder of a bank keeps its slot numbers, the further folders' kits take the free slots. Bank names: up to 8 of `A-Z 0-9 _`.
- The kit collections (`tmp/lxr`: the LXR factory SD image, HRTL's kits) are not in git, and not in `MicroDexed-touch/addon/SD`: their licences are unclear. So `tools/sdcontent.py` (a fresh `host/sd`), `tools/mksdimage.sh`, the test cards (`tests/host`) and the Android image (`tools/android-sdimage.sh`) have no banks; run `lxrkits.py --out host/sd` (or `--image`) again after them.
- Check: `tools/mdtctl.py lxr banks` (`USER FACTORY HRTLDLC HRTLUNTZ`), `lxr slotname 103` (bank 1, slot 3: `Metroid`).
- LXR patterns and songs as performances: `tools/lxr2mdt.py PROJDIR --pattern N... | --song N --perf NUM --sd DIR | --image IMG | --pi`, whole collections with `--fill FIRST LAST [--only A B]` (the unified sequencer's `useq.txt` and `lxrdrums.json`; formats, mapping, what isn't converted: `LXR_PATTERN_CONVERTER.md`).

## MT's tapes (synth plugin MT, `/VINTAGE/MELLOTRON`)
The synth plugin MT (amyx-vintage's `mt`, Michi71's PicoFaceMT) plays ten tapes: Taijiguy's recordings of a 1973 Mellotron M400S (serial #500), licensed [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), cut by Michi71 to attack plus a crossfaded loop. They are not in git and not built into any binary (7.4 MB): MDT reads them from the SD card, one file per tape in `/VINTAGE/MELLOTRON/` (raw 16-bit little-endian mono PCM, 22.05 kHz; the names and format of upstream MDT's VintageSynthCollection, so one card serves both). `MicroDexed-touch/third-party/Synth_AMYX_Vintage/tools/mt_tapes.py` (amyx-vintage's) writes them from a checkout of the collection:
```sh
git clone https://github.com/Michi71/PicoVintageSynthCollection ../tmp/pvsc     # (523cf0d; ../plugins/ has a clone)
T=../MicroDexed-touch/third-party/Synth_AMYX_Vintage/tools/mt_tapes.py
python3 $T ../tmp/pvsc host/sd/VINTAGE              # the desktop's card (a directory): host/sd/VINTAGE/MELLOTRON/*.RAW + CREDITS.txt
python3 $T ../tmp/pvsc /media/$USER/MDT/VINTAGE     # a mounted card (the Pi, the Teensy)
python3 $T ../tmp/pvsc host/sd/VINTAGE --tapes flute,choir   # some of them (each 0.7-0.8 MB of RAM when loaded)
python3 $T ../tmp/pvsc --list                       # the tapes, files, sizes
```
- Any subset works: Tape A / B / C name the tapes found (MDT's value names, "-": not on the card); a track whose tape is missing stays silent and the Synth Plugins page (and `plugin S`'s `status=`) says `MISSING: MELLOTRON/<TAPE>.RAW`. MT loads the three tracks' tapes when it needs them (the slot's create, a tape change: from `loop()`), into memory shared by every MT slot (the PSRAM on the Teensy), and lets go of one no track uses.
- The same files for the LV2 plugin (amyx-vintage): `${AMYX_DATA_DIR:-~/.local/share/amyx}/MELLOTRON/` (`mt_tapes.py ../tmp/pvsc` without a root writes there).
- `tools/sdcontent.py` (a fresh `host/sd`), `tools/mksdimage.sh`, the Android image and the test cards have no tapes: run `mt_tapes.py` again after them. The host tests make a test tape (`mt_tapes.py --synth`: sines in the flute's layout, no recording) where they need one (`tests/host/plugins_mt.sim`'s `# sd:` line).
- Sharing a card or an image with the tapes on it: keep `CREDITS.txt` (the CC BY 4.0 attribution) beside them.

## Instrument ids (2026-12-31): converting a card
This tree's own sequencer instruments moved out of upstream MDT's range, which numbers its VintageSynthCollection's engines there: the LXR Drums' note voice 67 -> 200, the synth plugin slots 68..75 -> 201..208 (MIDI instruments 19..28 -> 200..209); 67..81 are upstream's again (the plugin slot holding the engine's plugin: MD, SM, MT, J6, OB). `useq.txt` has the line `INSTIDS 2` since. MDT converts a file without it while loading (this tree's old numbering; upstream's files kept: a code 76..81, or `vintage.json` without `plugins.json` and `lxrdrums.json`), and the next save writes it converted. To convert a card once, so the files say what they are (and an older MDT build isn't mixed with them): `tools/useq_ids.py`, on the card's root (the ports' SD directory, a mounted card), its `PERFORMANCE/` or one performance; every `useq.txt` and `useqN.bak`; idempotent (files with the line are left alone), `--dry-run` reports only, `-v` lists the changed lines. No other file of a performance holds the ids.
```sh
tools/useq_ids.py --dry-run host/sd                          # the desktop's card (also the main checkout's port/host/sd)
tools/useq_ids.py host/sd
tools/useq_ids.py /media/$USER/MDT                            # a mounted card (the Pi, the Teensy)
# the phones (the package's launcher: postmarketOS on the S5 mini and the S III Neo, Arch Linux ARM on the Redmi): the card is a directory
scp tools/useq_ids.py USER@PHONE:/tmp/ && ssh USER@PHONE python3 /tmp/useq_ids.py --dry-run '~/.local/share/microdexed-touch/SD'
ssh USER@PHONE python3 /tmp/useq_ids.py '~/.local/share/microdexed-touch/SD'
```
- Stop MDT first (a running MDT saves its own copy over the file on the next performance save, converted anyway). `python3` is all the tool needs.
- The Android app's card is a FAT image (`files/sd.img` of `org.mdtport.microdexedtouch`): no conversion needed (MDT converts while loading); to convert it anyway, copy the image out (`adb exec-out run-as org.mdtport.microdexedtouch cat files/sd.img > sd.img`), mount it (`sudo mount -o loop sd.img /mnt`), `tools/useq_ids.py /mnt`, unmount, and copy it back with the app stopped.
- Upstream's `vintage.json` (a performance of upstream's, no `plugins.json`) is imported into the plugin slots when the performance loads (`PLUGIN_PLAN_VSC.md`, "Upstream compatibility"); nothing to convert.
- `tools/lxr2mdt.py` writes `INSTIDS 2`. Test: `tests/host/useq_ids.sh` (the converter), `tests/host/ids.sim` (MDT).

## Audio architecture (addon/teensyaudio)
- `AudioStream.h/.cpp` ported from `teensy-cores/teensy4` with a minimal diff. `update_all()` walks the graph directly. CPU statistics use `cntpct_el0`.
- `teensyaudio_platform.h`: one cross-core audio lock with non-counting `update`/`irqoff`/`noint` flags. They emulate `__disable_irq()` and `AudioNoInterrupts()` with Teensy semantics.
- `CTeensyAudioDevice`: I2S slave (the PCM5122 is the clock master, BCK = 64 fs, 24 bit). **Core 1 owns the I2S DMA**: TX and RX rings of 3 control blocks without interrupts. The audio core polls `CONBLK_AD`, renders with `update_all()` and writes the block straight into the TX buffer that has just been transferred. Nothing runs on core 0, so its IRQ latency cannot disturb the audio. Output latency is about 2 blocks.
- teensy-audio objects are compiled with `-DTEENSY_AUDIO_GENERIC_DSP`: the full-precision code paths with the C versions of the DSP intrinsics (`utility/dspinst.h`).
- `include/arm_math.h`: the portable CMSIS-DSP subset that MDT uses.

## Circle sound DMA findings (to report upstream, rsta2/circle)
`patches/circle-dma-sound-3-buffers.patch` documents both issues and fixes them in Circle. It is not applied: our audio path no longer uses Circle's sound DMA.
1. **Stale first burst**: with the 2-buffer ring, the completion IRQ refills the buffer the DMA engine has already prefetched as the next control block. So the first 2 frames (16 bytes) of every TX chunk come from the previous use of the buffer: a click every chunk, about -14 dB THD+N. Fix: a ring of 3, all pre-filled.
2. **Lost IRQs desync the buffer index**: `m_nNextBuffer` counts IRQs. Handling a UDP packet sometimes blocks IRQs on core 0 for > 3 ms (max measured interval 6.4 ms), two completions merge, and the index is off by one until the next slip. Glitches then come and go every few tens of seconds. Fix: derive the buffer from `CONBLK_AD`.

## MicroDexed-touch app (app/mdt, addon/arduino)
- The sketch is converted with `tools/ino2cpp.py` (prototypes like the
  Arduino builder) and built with all MDT sources against `addon/arduino`
  (Teensyduino 4.x API: Print/Stream/String/usb_midi/EventResponder from the
  Teensy core, Serial → logger, Serial1 → UART0, SD/SdFat → FatFs "SD:",
  Wire → I2C1, TeensyTimerTool, USBHost_t36 MIDI via packet queues) and the
  full portable Teensy Audio Library.
- Cores: 0 Circle + setup()/loop(), 1 audio, 2 hang monitor, 3 timers.
  Timer callbacks hold the audio lock like ISRs (they cannot preempt an
  audio update, unlike on the Teensy).
- MDT relies on zeroed heap memory (it zeroes all RAM at start); here
  malloc is wrapped (`--wrap=malloc`) to zero every allocation.
- Display: ILI9341_t3n drives `app/mdt/ili9341emu`, which renders at the
  ZynScreen's native 480×320: every logical pixel becomes a block
  (x·3/2, y·4/3), text is drawn with real fonts (`nativefont.cpp`, DejaVu Sans
  Mono Bold, generated by `tools/mkfont.py`) via a hook in
  `ILI9341_t3n::drawChar()`. `CMDTDisplay` copies changed areas from core 2.
  Plan and next steps: `UI_NATIVE_PLAN.md`. SD card only with `sdcard=1`.
- UI automation: `inject` command (enc l|r <n>, push l|r [long], s <1-4>,
  goto <menu id>, touch x y [ms]); `tools/uiwalk.py OUTDIR` screenshots every
  page (contact sheet).
- MIDI test input: `midiin` command, a USB MIDI event packet into the
  sketch's first unconnected USB MIDIDevice (`midiin 09 9C 24 64`: note-on channel 13,
  note 36: the LXR bass drum once the LXR Drums' channel is 13 (`lxr channels 13 14`
  or the MIDI channels page; off by default), `LXR_DRUMS_PLAN.md`).
- LXR Drums test aid: `lxr` command (triggers per track; `get P`,
  `set P V`, `cc C V`, `save N`, `load N`, `savesnd PATH`, `loadsnd PATH`,
  `channels [D N]`, ...: `lxrdrums.h`).
- GCC 15 vs Teensy's GCC: undefined behaviour gets deleted (Braids read
  past its buffer; ARM-only dspinst.h without returns). Check new code for
  `-Wreturn-type` and functions without a final branch.

## Test status
| Test | Result |
|---|---|
| T0 hardware discovery | done → `hal/zynthian_v4/HARDWARE.md` |
| T2.1 netboot + syslog + UDP reboot + watchdog | pass: reboot cycle ~26 s (3/3), hang → watchdog recovery 35 s |
| T2.1b crash log | pass: assert on the previous boot was reported with its stack |
| T2.2 I2C scan | pass: 20 21 48 4a 4d 60 (same as Linux) |
| T2.3 I2S sine L 1 kHz / R 1.5 kHz, loopback | pass 5/5: in L -6.2 dBFS, THD+N -85 dB; in R -6.1 dBFS, -84 dB; 0 glitches; L/R mapping correct |
| T2.4 audio core load / stability | polling DMA: 21/21 captures at -84.6 dB, 82,872 blocks (8 min, including a 60 s UDP flood) with 0 underruns, 0 overruns; render 21 us/block (2 sines) |
| **M2** Dexed over DIN MIDI (t30, `tools/dexedtest.py`) | pass on the polling DMA: notes 57/69/81 exact (±0.05 Hz), loopback THD+N -65 dB (= the Dexed sine itself), 3/3 note on/off received, release to silence, 16 voices = 16 % CPU of core 1, render ≤ 504 us of 2902 us, 0 xruns/underruns |
| DIN MIDI integrity (`tools/midiflood.py`) | pass: 12,000 CCs (36,000 bytes) at 90 % wire rate during a UDP flood, 0 lost. The host must pace its sending, rtmidi/ALSA drops events when unpaced |
| MIDI → audio latency (`tools/latencytest.py`) | UART rx → rendered: 0.1–2.7 ms (block quantization). UART rx → ADC loopback: 11.3–13.9 ms. Render → ADC is a deterministic 561 samples = 4 blocks + 49, i.e. 1 block more than the ring design predicts. To be checked with the Scarlett recording the DAC output directly |
| **M3** MicroDexed-touch headless (`app/mdt`) | boots to `loop()` in ~2 s without SD card; full MDT graph renders at 10 % of core 1; DIN note → -11.4 dBFS output (init voice, no SD); 3 underruns during setup() |
| ZynScreen display (`hal/zynthian_v4/zynscreen`, `app/mdt/mdtdisplay`) | pass: MDT screens shown correctly (orientation, colours confirmed on the panel), native 480×320 rendering with real fonts (all 56 pages walked), refresh on core 2; `tools/screenshot.py` fetches the canvas |
| MDT with SD card (`sdcard=1`) | pass: card mounted, samples and voices load in ~2 s, UI running; 96 underruns during loading (MDT holds AudioNoInterrupts while reading the card), 0 afterwards |
| Encoders and S1–S4 (`hal/zynthian_v4/zynmcp`, `app/mdt/mdtinput`) | pass: MCP23017 sampled at 1 kHz on core 3, 0 read errors; encoder 2 → MDT left, encoder 4 → MDT right (A/B crossed for MDT's direction), pushes work; S1–S4 work on the device (main menu, voice select, pattern editor, song) |
| Touch (`hal/zynthian_v4/zyntouch`, `app/mdt/mdttouch`) | works on the device ("works nicely"); ADS7846 read on core 2 with the display (shared SPI0, CE1 at 2 MHz, PENIRQ GPIO17, median of 5), mapped through the display scaling; calibration is a default guess (swap, 3900→200 both axes), override with `touchcal=` in cmdline.txt; `touch` command shows raw values |
| M32 controller, My Kontrol firmware (MDT `mykontrol.cpp`, build flag `MY_KONTROL`; `NI_CONTROLLERS_PLAN.md`, `MDT_FIRST_PLAN.md` step 3) | works on the device: handshake (firmware 0.9.0), knob pages with names and values on the keyboard, Instrument (follow) and Channel views, endless knobs → CCs, 4D navigation, buttons → S1–S4/pages/transport, lights and transport state. The stock-firmware HID path (M32 HID driver, first adapter in git d558983) is no longer used by MDT; its LED order was wrong |
| USB MIDI host (`app/mdt/mdtusbmidi`) | pass: xHCI plug and play, Komplete Kontrol M32 via the onboard hub → umidi1 → MDT midi_usb_1; notes play, 808 packets received while playing, 0 dropped. Not yet tested: MIDI out to the device, hot unplug/replug |

## Open issues
- **Core 0 IRQ blackout > 3 ms** while handling some UDP packets (Circle net stack / GENET driver; suspect: `new` inside the IRQ-level TX spinlock in `CBcm54213Device::SendFrame`). Audio is immune. DIN MIDI passed the flood test. USB MIDI works in normal playing, not stress-tested.
- **One unexplained block of output latency** (see the latency row). Candidates: the DMA reports the next control block as current earlier than assumed, or the TX path buffers more. Verify with Scarlett, then consider `AUDIO_BLOCK_SAMPLES` 64.
- The ARM runs at 600 MHz (Circle does not raise the clock). Use `CCPUThrottle::SetSpeed (CPUSpeedMaximum)` once thermals are checked. (app/mdt sets the maximum speed; temperature 50–58 °C so far.)
- **Postponed: audio dropouts while MDT reads the SD card.** ~100 underruns per boot (samples/voices loading) and a few on screen changes that load data, 0 otherwise. MDT wraps card access in `AudioNoInterrupts()`, which holds the audio lock, so core 1 cannot render while the EMMC reads. Options: let the audio core render with stale parameters instead of waiting (NOINT only defers object updates on the Teensy, I2S keeps playing the last blocks), larger output ring during loads, or faster card access (EMMC clock, read-ahead).
- **Touch slightly off** since the native renderer maps the full panel ("mostly works but a bit off"). The raw calibration is still the uncalibrated default (`swap,3900,200,3900,200`): measure the four corners with the `touch` command (raw values) and set the real range as default; check the panel → sketch mapping (`CMDTDisplay::PanelToSketch`) at the same time.
- **Duplicate Ethernet frames after an SD boot that follows a failed netboot** (EEPROM network first, TFTP directory hidden by `bootmode.sh sd`): ping returns each reply many times, TFTP installs stall and Circle's TFTP server hangs until a reboot. Not seen after a netboot or with SD first in the EEPROM (`eeprom-update.sh sd`). Cause unknown (the bootloader leaving GENET in another state?).
- **Crash safe mode:** a boot after a crash (crash log present) leaves the NI driver out, so a crashing driver cannot block booting and reporting. Found that way: Circle's xHCI allows one pending transfer per endpoint and no transfer timeouts (output reports are now synchronous).
- Synth_Dexed's init voice has transpose 48 and detune 0 (+2 octaves, flat). The t30 `init` command makes it neutral for the pitch tests.
- Before the crash log existed, one t23 boot hung right after the I2S `Start()` while cores 2 and 3 were halting. The issue has not recurred since core 2 runs the hang monitor. Watch for it, it may be a Circle multicore halt issue.
- Loopback latency is 4 blocks + about 50 samples (≈ 12.8 ms) with the current ring depths. To be tuned later.
