/* SPDX-License-Identifier: MPL-2.0 */
/* Where the code and data of the Synth Drums live.
 *
 * Teensy 4: code without FLASHMEM is copied to RAM1 (ITCM), in blocks of 32 KB taken from the variables. The about
 * 25 KB of the Synth Drums would cost a whole block (the RAM1 "free for local variables" of teensy_size), so all
 * of its functions are marked SD_CODE and run from flash: the instruction cache keeps the render loops, no
 * glitches were heard. Mark every new function of these files; check after a build that no code of them is left
 * in RAM1: list the sections of each object file of synth_drums (arm-none-eabi-objdump -h, in .pio/build/<env>/src/)
 * and look for ".text": only the Audio library's AudioConnection constructor and the start-up initialiser of
 * synth_drums_glue.cpp (together 52 bytes) may be there.
 * (FLASHMEM itself needs the Arduino headers, which the plain C files of the drum engine do not include.)
 *
 * Constant data: the Teensy 4 copies every plain `const` table, and every string literal, into RAM1 (DTCM). SD_DATA
 * keeps a constant table in flash (memory-mapped: it is read like any other array). Note that a table of POINTERS to
 * strings in flash still leaves the strings themselves in RAM1: name tables are char arrays (char t[N][LEN]).
 *
 * Working memory: SD_EXT places a large buffer in the Teensy 4.1's external PSRAM (EXTMEM), through the data cache.
 * Rules, because PSRAM is not cleared or initialised at boot (like DMAMEM, it is a NOLOAD section):
 *   - never give an SD_EXT variable an initialiser or rely on it being zero: it holds garbage after a reset;
 *   - initialise it at run time before its first use (the engine zeroes every voice, 909 slot and string line
 *     when it claims it; AudioSynthDrums constructs its state with placement new);
 *   - touch it only after checking sd_psram_ok() (no PSRAM chip fitted: any access faults).
 * Without PSRAM (Teensy 4.0), or with SYNTH_DRUMS_STATE_IN_RAM1 defined, SD_EXT is empty: plain RAM1 as before. */
#pragma once
#include <stdint.h>
#if defined(__IMXRT1062__)
#define SD_CODE __attribute__((section(".flashmem")))
/* for C++ inline functions in headers (class members): GCC will not put such a function in the same named section as
 * a plain one ("section type conflict"); the Teensy linker script takes every .flashmem* section to flash */
#define SD_CODE_INLINE __attribute__((section(".flashmem.inline")))
#define SD_DATA __attribute__((section(".progmem")))
#if defined(ARDUINO_TEENSY41) && !defined(SYNTH_DRUMS_STATE_IN_RAM1)
#define SD_EXT __attribute__((section(".externalram"), aligned(32)))   /* (32: a cache line) */
#define SD_EXT_IN_PSRAM 1
#endif
#else
#define SD_CODE
#define SD_CODE_INLINE
#define SD_DATA
#endif
#ifndef SD_EXT
#define SD_EXT
#define SD_EXT_IN_PSRAM 0
#endif

/* 1 when the PSRAM that SD_EXT data lives in is there (always 1 without SD_EXT). Defined in synth_drums.cpp: the Teensy
 * core's external_psram_size is not declared here, as MicroDexed-touch's UI.cpp declares it itself */
#ifdef __cplusplus
extern "C" int sd_psram_ok(void);
#else
int sd_psram_ok(void);
#endif
