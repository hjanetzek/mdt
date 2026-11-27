# Audio dropouts while loading: AudioNoInterrupts() around SD access

These are fixes from the Raspberry Pi / Linux port of MicroDexed-touch.
Loading a performance stops the audio for milliseconds: on the Teensy
(the audio interrupt doesn't run) and on the ports (the render thread waits).
On a slow device the gaps are audible. Two crashes found on the way are
included. All of this applies to the Teensy builds as well.

## Why the sections exist (history)

- **Inherited.** The first commit (3eb9f25d, 2021-11-21, imported from
  MicroDexed) already has 31 `AudioNoInterrupts()` sections in
  dexed_sd.cpp. The early ones wrap single SD calls:
  `AudioNoInterrupts(); SD.open(); AudioInterrupts();` and the same around
  `close()`. The JSON loaders hold the lock across open / `deserializeJson()` /
  close and assign the values afterwards, outside it.
- **SD playback in the audio interrupt, 2021-2025.** fb091b6c ("added Touch
  Preview of samples", 2021-11-22) added `AudioPlaySdWav` players. Their
  successor `WAV_preview_SD` played sample previews from the SD card. Such a
  player reads the SD card inside the audio update interrupt, and the SD
  library isn't reentrant. So SD access from the main loop had to keep the
  audio interrupt off. That was the reason for the sections.
- **Since 2025-01-12** (657e5623, "massive code reduction"), previews play from
  PSRAM. No audio object in MDT's graph reads the SD card anymore; only a
  commented-out `AudioPlaySdWav` line is left.
- **Copied since.** New loaders and savers kept the pattern: about 70
  sections in dexed_sd.cpp by 2.0.13, plus `PsramLoader::loadSample()`.
  Several now cover whole file reads and JSON parsing.

**Not an attempt at the freed-sample crash (fix 2 below)?** Probably not.
The sample loader's lock (e2f52467, 2024-09) and the custom-sample loaders
(1ba2d44a, f7d6e1c7, 2024-08) date from when `WAV_preview_SD` still read the
SD card in the audio interrupt, and they follow the existing JSON pattern.
In `loadSampleToDrums()` the old sample is freed *before* the locked section,
so the lock never covered the free. On the Teensy a player reading freed
PSRAM plays garbage but doesn't crash. The crash fixes in the loader's history
(b8f50e56, ea8d8f2b, fc87f831, 8180da90) are about loading order, double
frees, memory shortage and a lock left held, not about playback of freed
samples.

**DMA?** On the Teensy 4.1 there is no hardware reason for the lock. The
built-in SD card runs over SDIO, its own controller; Teensyduino's default
mode polls the controller's FIFO from the CPU. Audio output uses I2S with
eDMA, whose completion interrupt triggers the audio update. If the audio
interrupt fires during an SD read, the read just pauses. Writing PSRAM while
the audio interrupt reads samples from it is arbitrated by FlexSPI. With an
SD card on the audio board's SPI bus (older MicroDexed hardware) the bus is
shared, and the lock made sense there too.

So the lock around SD access is only needed while an audio object reads the
SD card. If one is added again, it needs the lock back, and then only around
the SD calls, as in the original MicroDexed code.

## Measured

A lock-hold trace (a test aid in the Linux port) records every hold of the
audio lock longer than 500 µs, with its caller. Measured on a Samsung
Galaxy S3 Neo (armv7, MDT's Linux build, 48 kHz, 960-frame periods): one
performance load ran these sections, all with the lock held across the file
I/O:

| caller | longest hold |
|---|---|
| `save_sd_braids_json()` (from `load_sd_braids_json(n, 0)`, slot 0) | 15.2 ms |
| `load_sd_multisample_presets_json()` | 7.2 ms |
| `load_sd_envelopes_json()` | 6.3 ms |
| `load_sd_samples_json()` | 4.6 ms |
| `load_sd_drummappings_json()` | 2.3 ms |
| `load_sd_epiano_json()`, `load_sd_multiband_json()`, `load_sd_braids_json()` | 1.3-1.8 ms |
| `get_sd_voice()` (8 per load), `load_sd_sys_json()`, `load_sd_performance_json()` | at start-up |

That's about 40 ms per performance load. With PREVIEW on the Load
Performance page, every encoder step does one, so the audio drops out
audibly.

After the fixes (same device, same test): no hold longer than 1 ms left from
the loaders. The audio no longer drops out while switching (54-149 silent
blocks per 10 s before, none after). On the desktop the longest hold went from
453 µs to under 70 µs.

## The fixes

Branch `upstream-audio-lock` on `hjanetzek/MicroDexed-touch`, based on
upstream `main` at 259129e3 (2.0.13), one commit per fix:

| # | commit | fix |
|---|---|---|
| 1 | 127f88c6 | strip_extension(): at most len - 1 characters into target |
| 2 | f6c9d5b0 | sample_release(): stop the sample players reading a sample before its memory is freed |
| 3 | 19eaed41 | PsramLoader::loadSample(): no AudioNoInterrupts() around the SD read |
| 4 | 359f86e2 | SD loaders: no AudioNoInterrupts() around the file I/O and JSON parsing |
| 5 | e9c2ab37 | SD savers: no AudioNoInterrupts() around writing the files |
| 6 | 61be9c1d | load_sd_braids_json(n, 0): Braids preset slot 0 written only when its content changes |
| 7 | 4b6f2fbc | nm_preview_free(): the preview player stopped before the noise preview is freed |

Each commit applies on `main` alone, so they can be picked one by one
(6 saves without the lock only together with 5).

### 1. Crash: stack overflow in strip_extension()

`strip_extension()` (used by `load_sd_voice()`, 4 times per performance load)
wrote `target[len]` one byte past a `BANK_NAME_LEN` (12) buffer, and
`strcpy`'d bank names of any length into it. Found with AddressSanitizer. Fix:
at most `len - 1` characters, terminated inside the buffer.

### 2. Crash: samples freed while a player reads them

`PsramLoader::unloadSample()` and two direct `extmem_free()` calls of drum
slots (UI.cpp, noisemaker.cpp) freed sample memory while a `PitchSamplePlayer`
could still be playing it. `stop()` only clears `playing`; an update already
in progress keeps reading. On the Teensy that only plays garbage, because
PSRAM stays mapped. On Linux the freed block is unmapped, and MDT crashed
with SIGSEGV when switching performances with PREVIEW on.

Fix: `sample_release(data, bytes)` stops every player whose sample lies in
the freed range (the drum voices and the WAV preview player), under
`AudioNoInterrupts()`, before the memory is freed. This lock is short and
correct: it makes sure the audio update is not in the middle of a block on
that sample.

### 3. The sample loader without the audio lock

`PsramLoader::loadSample()` held `AudioNoInterrupts()` for the whole read
of a sample. No player references the new memory before the function
returns, so the lock isn't needed there.

### 4. SD loaders without the audio lock

dexed_sd.cpp: every `load_sd_*_json()` (envelopes, drummappings,
drumsettings, voiceconfig, microsynth, fx, epiano, sys, multiband, samples,
slices, sidechain, granular, multisample_presets, braids, trio / analog
instances, performance) and the voice and name lookups (`load_sd_voice`,
`get_sd_voice`, `get_sd_data`, `get_bank_name`, `get_voice_name`,
`get_sd_braids_name`, the `check_sd_*_exists` functions), and the Synth
Drums' `synth_drums_read_file()`. The values were already assigned after
`AudioInterrupts()`, so only the file I/O and the JSON parsing left the lock.
The one exception is `load_sd_noisemaker_json()`, which assigned under the
lock. Its `nm_params` belong to the offline noise generator, not the audio
graph, so the lock isn't needed there either.

Two existing problems are fixed on the way:

- **Lock never released on errors.** `get_sd_voice()` and `get_sd_data()`
  returned with the lock held on a bad sysex file, and
  `load_sd_drumsettings_json()` did when the file was missing.
- **Nesting.** `load_sd_performance_json()` had sections of its own around
  the nested loaders. The lock is a flag, not a counter, so the first nested
  `AudioInterrupts()` ended them anyway.

### 5. SD savers without the audio lock

Every `save_sd_*_json()`, `save_sd_performance_json()`,
`check_performance_directory()`, `save_sd_voice()`, `put_sd_voice()`,
`write_sd_data()`, `save_sd_bank()`, `synth_drums_write_file()`, the trio /
analog savers, `saveNoiseToSdCard()`, `saveCustomSampleToSdCard()`. Saving
only reads state. `put_sd_voice()` and `write_sd_data()` no longer return
with the lock held on a bad sysex file.

### 6. Braids preset slot 0 written only when it changes

`load_sd_braids_json(n, 0)` saves the performance's Braids settings as
preset slot 0 ("FROM PERF", /BRAIDS/pb00.json) on every performance load.
That's a 15 ms SD write, and wear on the card. Now it's written only when the
content changed (a hash of the written fields), or when the file is
missing, and without the lock.

### 7. Crash: the noise preview freed while it plays

`nm_preview_alloc()` frees the previous noise preview (`nm_preview_free()`)
while `WAV_preview_PSRAM` may still be playing it (`playRaw()`). It's the same
bug as fix 2, so `nm_preview_free()` calls `sample_release()` first.

## Testing

- Teensy builds (psram-capacitive, progmem_capacitive) compile without new
  warnings, with RAM1 unchanged (free for local variables: 114080 and
  102624 bytes, as on main).
- Linux build: regression tests, an AddressSanitizer build switching
  performances with PREVIEW (no errors), the Samsung S3 measurements above.
- Not tested on Teensy hardware: please listen to a performance switch with
  PREVIEW on the Teensy, before and after.

## Left for later

- `sequencer/unified_seq_io_sd.cpp`: `UseqSdIO::openRead()` / `openWrite()`
  take the lock and `close()` releases it, so the caller's line parsing (and
  writing) happens inside it. On the S3 that's still up to 0.7 ms. It
  probably needs no lock either, but that needs a check of what the
  sequencer assigns there.
- `ag_drain_midi_out()` (Ambient Garden) takes `__disable_irq()` for a 3-byte
  queue copy. On the ports a preempted main thread can then hold the audio
  for about 1 ms; a lock-free queue would avoid that.
- The serial file manager (filemanager.cpp) holds the lock across USB serial
  transfers, probably for timing on the Teensy; left as it is.
