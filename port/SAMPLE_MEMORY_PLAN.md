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
