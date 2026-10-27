# Sample memory on the Pi: plan

Status: not started (2026-10-27). Goal: let MDT on the Pi use the RAM it has for samples, instead of the Teensy's 16 MB PSRAM budget.

## Measured (2026-10-27, `tools/mdtctl.py mem`, MDT in `loop()`)

```
ram 2048 MB, heap low free 899540 KB, heap high free 1048576 KB
```

| Memory | Size | Use |
|---|---|---|
| Pi 4 RAM | 2 GB | |
| Low heap (below 1 GB) | about 910 MB, 878 MB free | everything MDT allocates, samples included |
| High heap (above 1 GB) | 1024 MB, all free | unused |
| Kernel image | 2.9 MB (32 MB reserved, `KERNEL_MAX_SIZE`) | |

- MDT uses about 30 MB. That is an estimate: Circle reports free space, not the heap size (`GetHeapFreeSpace()` counts space never handed out; freed blocks are not included).
- In circle-stdlib, `malloc()` and `new` are Circle's allocator, set to `HEAP_LOW` (`HEAP_DEFAULT_MALLOC`, `HEAP_DEFAULT_NEW` in `circle/sysconfig.h`). So nothing uses the high heap.

## What limits samples today

- **Byte budget.** `psram_free_bytes = external_psram_size * 1048576` (`MicroDexed-touch.ino`); `PsramLoader` refuses samples beyond it. The port sets `external_psram_size = 16` (`addon/arduino/arduino_core.cpp`, like the MDT PCB): about 3 minutes of mono 44.1 kHz. The variable is a `uint8_t`, so the port alone can raise it to 255 MB at most.
- **Slots.** `NUM_CUSTOM_SAMPLES 20` (`config.h`) samples loaded from the SD card; the 71 built-in drum samples are compiled in (flash).
- **Allocation.** `extmem_malloc()` is `malloc()`, i.e. the low heap, shared with the rest of MDT.

## Steps

### 1. Raise the budget (port only)
- `addon/arduino/arduino_core.cpp`: `external_psram_size = 255`.
- Also check what MDT shows with it: the system info page (`UI.cpp`, PSRAM size) and `system_tests.cpp` (PSRAM test over `external_psram_size` MB). The test must not walk 255 MB of unallocated memory; skip it or limit it on the port.
- Effort: small. Gives 16× the space.

### 2. Samples in the high heap (port only)
- `extmem_malloc/calloc/realloc/free` in `arduino_core.cpp`: allocate with `CMemorySystem::HeapAllocate (nSize, HEAP_ANY)` (the high heap, the low heap when that is full), free with `HeapFree()`. `realloc` needs the old block size: Circle has no `realloc` for a heap type, so allocate, copy, free (the heap's block header has the size).
- Samples are read by the CPU only (no DMA), so memory above 1 GB is fine for them.
- Check the other `extmem_malloc` users (`livesequencer.cpp`, `livesequencer.h`, `offline_reverb`): CPU-only as well?
- Effort: small. The low heap stays for Circle's DMA buffers and the rest of MDT.

### 3. More than 255 MB, more slots (MDT feature)
- In MDT, so it stays Teensy-compatible (`MDT_FIRST_PLAN.md`): a wider type for the PSRAM size (`uint8_t external_psram_size` is used in `UI.cpp`, `system_tests.cpp`, `oled_and_led_rings.cpp`, the sketch), and a `config.h` flag for `NUM_CUSTOM_SAMPLES` (UI lists and the APC/Jam sample scrolling assume the count: `apc.cpp`, `maschine_jam.cpp`, `noisemaker.cpp`, `drumset.h`).
- Check the Teensy build (`tools/teensy-build.sh`) and the `.sim` tests.
- Effort: medium; only worth it once 255 MB or 20 slots are a real limit.

## Checks
- `tools/mdtctl.py mem` before and after loading samples: the high heap shrinks, the low heap does not.
- Load more than 16 MB of custom samples, play them; audio underruns (`mdtstats`) do not rise.
- Desktop build (`port/host`): `extmem_*` there stays `malloc()`.

## Large libraries: loading, USB drives, streaming

### Measured storage speed (2026-10-27, `speedtest VOL: MB`)

The control command `speedtest SD:|USB: MB` writes a file in 64 KB chunks (FatFs), reads it back and deletes it; `usbmount` mounts the first USB drive as `USB:`. Both run on core 0, beside the audio core.

| Storage | Read | Write | Underruns during the test |
|---|---|---|---|
| SD card (30 GB, Circle EMMC driver) | 15.2 MB/s | 4.7 MB/s | 0 |
| USB 3 stick (SanDisk Ultra USB 3.0, 117 GB, SuperSpeed, FAT32), 64 MB | 66.8 MB/s | 24.9 MB/s | 0 |
| the same stick, 256 MB | 60.0 MB/s | 19.8 MB/s | 0 |

- Loading 1.8 GB would take about 2 minutes from the SD card and about 30 s from the stick. An SSD may be faster; how far Circle's mass storage driver (one bulk transfer at a time) gets is not measured.
- Reading the card or the stick by itself causes no underruns: MDT's load dropouts (`port/README.md`, open issues) come from holding the audio lock (`AudioNoInterrupts()`) during its SD access, not from the reading.
- Circle's xHCI driver needs DMA buffers above the kernel image: a `FATFS` or read buffer for a USB drive must be on the heap, not static (`assertion failed: (uintptr) pBuffer > MEM_KERNEL_END`).

### Options

1. **Load what is needed (today's model).** MDT loads the samples of the current performance or drum set. RAM limits one set, not the library; boot time grows only with that set. Keep this.
2. **Don't block audio while loading.** Read the file without the audio lock (into a new buffer), take the lock only to swap the sample in. Fixes the existing load dropouts and allows loading in the background after boot (the UI is up, samples become playable as they arrive). In MDT (`PsramLoader`, `AudioNoInterrupts()` around SD access), so the Teensy gets it too.
3. **A USB drive as sample store.** A second volume beside `SD:` in MDT's file layer (`USB:` on the Pi; on the Teensy USBHost_t36 has mass storage too), for the sample browser and loading. Loading is 4× faster than from the card.
4. **Streaming** (only for libraries larger than RAM that must be playable at once): keep the first 100–500 ms of every sample in RAM, a reader on core 0 refills a ring buffer per playing voice, the audio core reads only RAM, a voice whose buffer runs dry drops out. Boot reads only the beginnings (2000 mono samples × 200 ms ≈ 35 MB, about 1 s from the stick). A new sample engine in MDT; TeensyVariablePlayback's streaming reads files inside the audio update, which on the Pi would mean file access from the audio core (not allowed: Circle's USB and FatFs run on core 0).

### Caches

- **DMA:** samples are read by the CPU only, so they need no cache maintenance; buffers a Circle driver reads or writes (USB, SD) only have to be on the heap (see above), the driver cleans and invalidates them. Our own DMA (I2S audio, `teensyaudiodevice.cpp`) uses `HEAP_DMA30`, 64 byte aligned buffers of whole cache lines, invalidate before reading RX, clean after writing TX.
- **Cache pollution (options 2 and 4):** all memory is normal write-back cacheable (Circle's default page tables). Many voices reading large samples pass a lot of data through the 1 MB L2 cache, which all four cores share; that can evict the audio graph's working set and raise the audio core's render time. Not seen so far: the audio core runs at about 12 %, 0 underruns during the storage tests.
- **Measure before changing anything:** maximum render time (`mdtstats`) with many sample voices playing long samples, compared with short ones.
- **If it shows:** first prefetch and non-temporal loads (`PRFM PLDL1STRM`, `LDNP`) in the sample player; a non-cacheable region (Circle's translation tables) only as a last resort, since every uncached access is much slower.

Order: steps 1–2 above (budget, high heap), then option 2, then option 3; option 4 only if libraries outgrow the RAM.
