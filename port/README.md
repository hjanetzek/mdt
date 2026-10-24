# MDT → Circle port: dev loop

Plan: `../PORT_PLAN.md`. Target hardware: `hal/zynthian_v4/HARDWARE.md`.

## One-time setup (done 2026-10-24)
- Toolchain: `../toolchain/arm-gnu-toolchain-15.2.rel1-x86_64-aarch64-none-elf/bin` (add to `PATH`)
- `../circle-stdlib` (same Circle 51.1.1 as `../circle`), configured with
  `./configure -r 4 -p aarch64-none-elf- -o ARM_ALLOW_MULTI_CORE -o SAVE_VFP_REGS_ON_IRQ --kernel-max-size 32`
  plus `patches/circle-dma-sound-3-buffers.patch` (see below).
- `../teensy-audio`: branch `circle` = `patches/teensy-audio-generic-dsp.patch` (uncommitted).
- Pi EEPROM: `BOOT_ORDER=0xf12` (network, then SD), `DHCP_TIMEOUT=20000`. The original config is in `/root/bootconf.orig.txt` on the Zynthian SD.
- Host: `sudo tools/netboot/host-setup.sh` (ufw) and `sudo tools/netboot/start.sh` (dnsmasq proxy-DHCP + TFTP, unit `mdt-netboot`). It only answers the Pi's MAC.
- Analysis venv: `python3 -m venv .venv && .venv/bin/pip install numpy`

## Loop
```sh
export PATH=$PWD/../toolchain/arm-gnu-toolchain-15.2.rel1-x86_64-aarch64-none-elf/bin:$PATH
python3 tools/syslog.py pi.log &             # Pi log, UDP 5514
make -C addon/teensyaudio && make -C tests/device/t23_audio
tools/deploy.sh tests/device/t23_audio/kernel8-rpi4.img   # copy to TFTP + reboot (~25 s)
tools/mdtctl.py ping | uptime | reboot | hang | panic | <app commands>
.venv/bin/python tools/audiotest.py          # loopback capture + analysis (cable out -> in)
```
- If `start.sh` is not running, the Pi falls back to Zynthian OS on the SD after about 20 s (`ssh root@192.168.178.91`).
- `devkit/netdebug.*` and `devkit/crashlog.*` (link both into every kernel):
  - syslog, the UDP control port 5000, and a 10 s hardware watchdog. Call `CNetDebug::StartWatchdog()` first in `Initialize()` and `Alive()` in the main loop.
  - **crash log**: on a panic, assert or exception, the log ring is saved below `MEM_KERNEL_END` and the Pi reboots at once. The next boot sends it as `>>> ...` lines. Run `CCrashLog::MonitorRun()` on a spare core (2) to also catch hangs, i.e. a stalled `Alive()` heartbeat for 4 s.
  - The syslog daemon only runs when the main task yields, so a hang before the first `Sleep()` shows nothing live. Use `CHECKPOINT()` (log + 200 ms sleep) during bring-up.
- With no HDMI attached, `CScreenDevice::Initialize()` fails, so the log falls back to `CNullDevice`.
- **Changing Circle headers** (e.g. `dmasoundbuffers.h`): `make clean` the addon and kernels too. Make does not track headers across libraries, and a stale class layout corrupts memory silently.

## Audio architecture (addon/teensyaudio)
- `AudioStream.h/.cpp` ported from `teensy-cores/teensy4` with a minimal diff. `update_all()` walks the graph directly. CPU statistics use `cntpct_el0`.
- `teensyaudio_platform.h`: one cross-core audio lock with non-counting `update`/`irqoff`/`noint` flags. They emulate `__disable_irq()` and `AudioNoInterrupts()` with Teensy semantics.
- `CTeensyAudioDevice`: I2S slave (the PCM5122 is the clock master, BCK = 64 fs, 24 bit). The graph runs on core 1, and lock-free rings connect it to the DMA IRQs on core 0, two blocks ahead.
- teensy-audio objects are compiled with `-DTEENSY_AUDIO_GENERIC_DSP`: the full-precision code paths with the C versions of the DSP intrinsics (`utility/dspinst.h`).
- `include/arm_math.h`: the portable CMSIS-DSP subset that MDT uses.

## Circle DMA sound fix (patches/circle-dma-sound-3-buffers.patch)
With the stock 2-buffer DMA ring, the first 2 frames (16 bytes) of every TX chunk were stale, i.e. from the previous use of that buffer. That gives a click every chunk, measured at about -14 dB THD+N in the loopback. The DMA engine prefetches the start of the next control block, and with two buffers that is the buffer the completion IRQ is about to refill. The patch pre-fills all buffers and uses a ring of 3. Result: -85 dB THD+N, no glitches. This affects every Circle I2S/PWM sound user and should be reported upstream (rsta2/circle).

## Test status
| Test | Result |
|---|---|
| T0 hardware discovery | done → `hal/zynthian_v4/HARDWARE.md` |
| T2.1 netboot + syslog + UDP reboot + watchdog | pass: reboot cycle ~26 s (3/3), hang → watchdog recovery 35 s |
| T2.1b crash log | pass: assert on the previous boot was reported with its stack |
| T2.2 I2C scan | pass: 20 21 48 4a 4d 60 (same as Linux) |
| T2.3 I2S sine L 1 kHz / R 1.5 kHz, loopback | pass 5/5: in L -6.2 dBFS, THD+N -85 dB; in R -6.1 dBFS, -84 dB; 0 glitches; L/R mapping correct |
| T2.4 audio core load / stability | 0.4 % CPU (2 sines + 2 mixers), 37k blocks with 0 underruns, 0 overruns |

## Open issues
- Before the crash log existed, one t23 boot hung right after the I2S `Start()` while cores 2 and 3 were halting. The issue has not recurred since core 2 runs the hang monitor. Watch for it, it may be a Circle multicore halt issue.
- Loopback latency is 4 blocks + about 50 samples (≈ 12.8 ms) with the current ring depths. To be tuned later.
