# Android (NDK) port of MDT: plan

Goal: MicroDexed-touch as a lean Android app (phone or tablet, arm64), from the same sources as the Teensy, Circle and Linux builds, with USB MIDI controllers (My Kontrol M32) and the Maschine Jam over USB OTG. Like the other ports it only provides the platform (`MDT_FIRST_PLAN.md`): features stay in MicroDexed-touch.

## 1. Survey (2026-10-26)

- **Compiler:** the NDK only has clang. The whole desktop build now builds with clang and passes `tests/host` (`cmake -S host -B host/build-clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang`, `MDT=host/build-clang/mdt tests/host/run.sh`). It took three small MDT fixes (MDT 4896fc66): `const char*` from `strrchr()`/`strstr()`, and the `EditableValue` templates instantiated in `editableValue.cpp` (`extern template` in the header). GCC, the Teensy and Circle still build; the desktop no longer needs `-fpermissive`.
- **What SDL2 does on the desktop:** one 480×320 RGB565 streaming texture, mouse and key events, one audio callback (`host/hostwindow.cpp`, `host/hostaudio.cpp`). Everything else of `host/` is POSIX: threads as cores, the control port (UDP), FatFs on an image file, the virtual MCP23017, the device slots of `CMDTUSBMIDI`.
- **ABI:** arm64 like the Pi. `char` is unsigned on ARM: `-fsigned-char` as in the other builds. The zeroed heap (`--wrap=malloc`, the zeroing `operator new` of `addon/arduino/zeromalloc.cpp`) works with bionic as with glibc.
- **SD content:** `MicroDexed-touch/addon/SD` is 34 MB.

## 2. Support libraries: native APIs, not SDL

| Desktop | Android | Notes |
|---|---|---|
| SDL window, texture | `NativeActivity` + `ANativeWindow`: `ANativeWindow_setBuffersGeometry(480, 320, WINDOW_FORMAT_RGB_565)`, lock, copy the canvas, unlock and post | No GL; the compositor scales. MDT's canvas is RGB565 already. About 200 lines. |
| mouse → touch | `AMotionEvent` → the existing touch path (`InjectTouch`), scaled to canvas pixels | About 50 lines. |
| SDL audio | AAudio (Android 8+), callback mode, `AAUDIO_PERFORMANCE_MODE_LOW_LATENCY`; the callback thread becomes core 1 | About 120 lines. Oboe adds only an OpenSL ES fallback for older Android. MDT runs at 44.1 kHz, most devices at 48 kHz: AAudio resamples. |
| ALSA MIDI (`hostmidi.cpp`) | AMidi (Android 10+): `AMidiOutputPort_receive`, `AMidiInputPort_send` in native code | A device is opened from Java (`MidiManager.openDevice`, `AMidiDevice_fromJava`), so a small Java subclass of `NativeActivity` is needed. A device is one "USB MIDI device", its ports are the cables, as on ALSA. Hotplug: `MidiManager.DeviceCallback`. About 250 lines native, 100 Java. |
| hidraw (`hosthid.cpp`, the Jam) | `UsbManager` (permission dialog), `UsbDeviceConnection.getFileDescriptor()` in Java; native interrupt transfers on that descriptor (usbdevfs URBs), or libusb (`libusb_wrap_sys_device`) | Apps get no hidraw access. About 200 lines with the permission flow. |
| SD image (`--sd`) | FatFs on a sparse 2 GB image in the app's files directory; on the first start `f_mkfs()` and the SD content copied from the APK's assets | `diskio_host.cpp`, `ffsystem_host.cpp` unchanged. At least 1 GB, see `LINUX_BUILD_PLAN.md`. Later: export and import of the card. Since 2026-12-12 only Android uses the image: FatFs is the port's copy (`host/third-party/fatfs`, `HOST_SD=fatfs`), the Linux build's card is a directory. |
| control port | UDP on the device (INTERNET permission) | `adb forward` forwards TCP only: a TCP option for the control port, or the emulator's port redirection, for remote tests. |

**Why not SDL2 (or SDL3):** SDL would bring the same window, touch, audio and lifecycle code as the desktop, at the price of its own Java activity (`SDLActivity`) and a library of about 1 MB, and it still has no MIDI, so the Java glue is needed anyway. Its hidapi (`SDL_hid_*`, with Android's USB permission handling) might cover the Jam; not checked whether it accepts devices that are not game controllers. SDL2 is in maintenance; if one front end for desktop and Android is wanted later, SDL3 is the one to look at.

**`NativeActivity`, not `GameActivity`:** `NativeActivity` is part of the platform; `GameActivity` (AGDK) has better input and inset handling but brings AndroidX.

**Minimum:** Android 10 (API 29, AMidi), arm64-v8a.

## 3. Navigation without encoders

MDT needs its two encoders and S1–S4; touch alone does not reach every page.
- **On-screen controls** next to the 480×320 canvas (landscape): two encoder strips (drag = turn, tap = push, long press = long push) and S1–S4, drawn by the port, feeding MDT's `virtual_input` (`virtual_input_turn()`, `virtual_input_push()`, `virtual_input_shortcut()`), the path My Kontrol uses.
- **Hardware controllers** over USB OTG: a My Kontrol keyboard or the Jam navigates as on the Pi.

## 4. Lifecycle

- Pause (`APP_CMD_PAUSE`, `APP_CMD_TERM_WINDOW`): stop the audio stream, drop the window surface; MDT's threads keep running (the sketch idles), the state stays in memory as long as the process lives.
- Resume: new surface, full redraw (`ILI9341` emulation canvas), audio restarted.
- Kill: MDT saves only on request (as on the Teensy); optional later: save the performance on `onStop`.
- `My Kontrol`: `mykontrol_bye()` on pause, so the keyboard returns to its own behaviour.

## 5. Design

- `port/host/` is split into a shared POSIX core (platform, time, FatFs, board, control port, the device slots of `CMDTUSBMIDI` and HID) and the Linux front end (SDL window and audio, ALSA, hidraw).
- `port/android/`: the second front end (window, touch, AAudio, AMidi, USB HID, first start), the Java class, the build files.
- Shared source lists as now (`app/mdt/mdt-sources.mk`, `addon/*/sources.mk`), read by the Android build.
- Defines: `MDT_CIRCLE` (port build) and `MDT_HOST` as on Linux; Android-only code tests `__ANDROID__`.

## 6. Build

- **CMake** (preferred in general): one `CMakeLists.txt` for the host builds with the shared source lists, the desktop as one target, Android through Gradle (`externalNativeBuild`) or the NDK's CMake toolchain file directly.
- Leaner alternative: a Makefile with the NDK's clang, then `aapt2`, `d8` (the Java class), `zipalign`, `apksigner` by hand. Fewer dependencies, more upkeep.
- APK contents: `libmdt.so`, the Java class, the SD content as assets (34 MB, compressed).

## 7. Steps

1. [x] **Split `host/`** (2026-10-26) into `host/core/` (startup and threads `hostapp`, platform, time, FatFs, virtual board, touch and screenshots `hostdisplay`, the audio render loop `hostaudio`, MIDI device list, virtual devices and `CMDTUSBMIDI` `hostmidi`, HID hand-over `hosthid`, control port; list `core/sources.mk`) and `host/linux/` (`main`, SDL window `hostwindow` and audio `sdlaudio`, ALSA `alsamidi`, `hidraw`). The interfaces a front end implements: `CHostAudio::Render()` from its audio callback, `host_touch_set()`, a `CHostMIDIDevice` per MIDI device, `host_hid_raw_attach()/report()/detach()`. `tests/host` passes with GCC and clang; it now starts every test from a pristine card image (`tests/host/build/`).
1b. [x] **CMake** for the host builds (2026-10-26): `host/CMakeLists.txt` (Linux front end) and `host/core/HostCore.cmake` (object library `mdtcore`, link options `mdtcore_link`, the sketch conversion, also for cross compiling); `cmake/MakeVars.cmake` reads the Circle build's `*.mk` source lists, which stay the single source of truth. The host Makefile is gone. GCC and clang pass `tests/host`.
2. [x] **Android skeleton** (2026-10-26): `android/` (`main.cpp` with `android_native_app_glue`, `androidwindow` RGB565 buffer of the window's aspect ratio with the canvas centred, `aaudioout`, stdout/stderr to logcat), `android/CMakeLists.txt` (NDK toolchain, `HostCore.cmake`, version script exporting only `ANativeActivity_onCreate`, so `--gc-sections` works in the shared library), `tools/android-build.sh [ABI...] [--install]` (CMake per ABI, `aapt2`, `zipalign -P 16`, debug signature; no Gradle, no Java yet). On the emulator (API 37, x86_64): boots, display, touch, Back = left encoder push, pause/resume (AAudio stopped and restarted), control port on its own thread (`adb shell "echo mdtstats | timeout 2 nc -u 127.0.0.1 5000"`); AAudio renders in real time (≈345 blocks/s, no underruns, 2–3 % CPU; the emulator offers no low latency mode).
   - Found on the way: bionic has no `fcvt()` (now a portable `fcvtf()` in `hostplatform.cpp`, same results as glibc's); `input tap` is shorter than MDT's touch polling (a touch now lasts at least 80 ms, `hostdisplay.cpp`); with target SDK 36+ Back always finishes a `NativeActivity` (predictive back), so target SDK 35 and `enableOnBackInvokedCallback="false"`.
   - Pixel 2 (2026-10-27, Android Studio debug build): window 1920×1080 (16:9), buffer 576×324; the controls needed a buffer at least as wide as the canvas plus both margins (`androidwindow.cpp`), labels fall back to the small font on the narrow buttons.
   - Pixel 9 Pro (2026-10-26): AAudio low latency on the exclusive MMAP path, 89-frame bursts (2 ms), buffer 267 frames (6 ms), no xruns (`dumpsys media.aaudio`) and no MDT underruns; window 2142×960, buffer 714×320. The phone needs no udev rule here (systemd's uaccess); `adb` asks for the debugging authorization once.
   - Open: the gesture navigation bar overlaps the bottom of the canvas (immersive mode needs Java, step 4/5); the library is 22 MB per ABI with debug info (strip for release, step 7).
3. [x] **First start** (2026-10-26): `tools/android-build.sh` puts the image of `tools/mksdimage.sh` into the APK as `assets/sd.img` without its empty end (38 MB of 2 GB, 22 MB compressed; rebuilt when the SD content changes). On the first start `android/main.cpp` copies it to the app's files directory and extends it to 2 GB (sparse, 0.3 s); afterwards the card is the user's, an update of the app leaves it alone. On the emulator: performance, voices (DX1 "PIANO E4"), MIDI channels as on the desktop.
   - Bionic's FORTIFY aborted at a `snprintf()` size error in MDT's `check_internal_sd_card()` (fixed, MDT 4989f3a4); the desktop build now has `_FORTIFY_SOURCE=2` too, and a walk over all 56 pages with it found nothing else.
4. [x] **Navigation overlay** (2026-10-26; since 2026-11-26 shared with the SDL window's `--controls` as `host/core/hostcontrols.cpp`, `CHostControls`, with the buffer geometry `GetBufferSize()`): `android/androidcontrols.cpp` draws two encoder strips and S1–S4 in the margins (left: L, S1, S2; right: R, S3, S4; disabled when the margins are narrower than 48 buffer pixels). Strip: drag = turn (a detent per 12 buffer pixels; left: up = clockwise as PageUp, right: down = clockwise as the Down key), tap = push, held still 500 ms = long push. Touches are routed per finger (one on the canvas, others on the controls). The controls go through a thread-safe queue in the core (`host_input_turn()/push()/shortcut()`, `core/hostapp.cpp`) to MDT's `virtual_input` in the sketch's loop; `virtual_input_push()` got long pushes (MDT). On the emulator: S1/S2/S4 open their pages, R moves the selection, L goes back, a long R push opens voice select.
   - Hiding the gesture navigation bar: done with step 5's Java class (immersive, bars on swipe).
5. [x] **AMidi** with the Java glue; My Kontrol in host mode (`tests/host`'s behaviour on a real keyboard).
   - [x] Code (2026-10-26): `android/java/.../MDTActivity.java` (a `NativeActivity`: `MidiManager` opens USB MIDI devices, also when plugged in later, and hands them to `nativeMidiDeviceOpened()`; full screen with the system bars hidden), `android/amidi.cpp` (`CAMidiDevice`, a `CHostMIDIDevice` per device: AMidi output ports read by a thread, input ports written; port = cable; product name as on Linux), `javac` and `d8` in `tools/android-build.sh`, the JNI functions exported (`exports.map`). On the emulator: starts, full screen, Back still MDT's.
   - [x] On the Pixel 9 Pro with the M32 (USB-C OTG; adb over Wi-Fi, wireless debugging): opened by MidiManager ("My Kontrol M32", 2 out, 2 in), `midi_usb_1`, My Kontrol in host mode (`mykontrol connected`). JNI needs `System.loadLibrary ("mdt")` in `MDTActivity`: `NativeActivity` loads the library itself, which JNI's lookup does not see.
6. [x] **USB HID** for the Jam (2026-10-26): `MDTActivity` (Java) finds the Jam with `UsbManager` (at start and on `USB_DEVICE_ATTACHED`), asks for the permission (Android's dialog), opens it, claims the HID interface (interrupt IN, OUT) and hands the descriptor to `android/usbhid.cpp`: a thread reads input reports (usbdevfs interrupt transfers), output reports go to interrupt OUT (or `SET_REPORT` without it), connected through `host_hid_raw_attach()` as `hidraw` on Linux. Detach on `USB_DEVICE_DETACHED`. On the Pixel 9 Pro: interface 0, endpoints 0x81/0x01, `jam=connected`, input events arrive.
   - Open: the permission dialog comes on every plug-in (no "always" without a USB device filter in the manifest, which needs resources: later).
7. [x] **Packaging** (2026-10-26): `tools/android-build.sh` strips the libraries (2.9 MB instead of 23 MB per ABI; `--symbols` keeps them, the unstripped ones stay in `android/build/ABI/` for `ndk-stack`), compiles resources (`android/res`, the icon of `tools/android-icon.py`), sets the version (MDT's `firmware_version` + `-android`, the port's commit count; `--replace-version`), signs with the debug key or a release key from `MDT_KEYSTORE`, `MDT_KEY_ALIAS`, `MDT_KEYSTORE_PASS` (`MDT_KEY_PASS`). APK: 28 MB with both ABIs (22 MB of it the SD image), 25 MB arm64 only.
   - The Jam: a USB device filter (`res/xml/device_filter.xml`) starts MDT (`singleTask`) when it is plugged in, and Android can remember the permission.
   - The screen stays on (`AWINDOW_FLAG_KEEP_SCREEN_ON`), except while MDT's screensaver shows (`ui_screensaver_running()`, MDT).
   - Android Studio (2026-10-26): `android/settings.gradle.kts`, `build.gradle.kts` (AGP 9.4.1, Gradle 9.8.2 wrapper) wrap the same `CMakeLists.txt` (built `RelWithDebInfo` also for debug: real time audio), `java/`, `res/`, manifest; a task generates the icon and the SD image (`tools/android-sdimage.sh`, shared with the script). Output in `android/build/gradle`. The manifest has no `package` (AGP's namespace), the script adds it to its copy. Tested: `./gradlew assembleDebug` runs on the Pixel.
   - Open: a CI build; a release key (the user's).

Each step is a milestone with commits in all touched repositories.

## 8. Needed

- Android SDK command-line tools, a recent NDK and the build tools (none installed on the development PC yet).
- A phone or tablet with USB OTG for the controllers; the emulator is enough for steps 1–4.

## 9. Open questions

- Audio latency and stability on typical devices: AAudio's MMAP path is not available everywhere; MDT renders 128-frame blocks.
- Big.LITTLE scheduling: the sketch thread polls (`usleep(200)` on the desktop); thread affinity or `sched_setattr` for the audio and sketch threads.
- SDL's hidapi on Android for the Jam, instead of the own USB code (step 6).
- Storage access later: the SD image or a real directory (Storage Access Framework) for exchanging performances and samples.
