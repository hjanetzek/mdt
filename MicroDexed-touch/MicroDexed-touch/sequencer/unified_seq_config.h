// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_config.h : sizes, platform lock and memory allocation
// ============================================================================
#pragma once

// Every unified_seq file checks this number. Files from different
// deliveries stop the build with a clear message: always copy all of them.
#define USEQ_FILES_VERSION 41

#ifndef USEQ_HOST_TEST
#include "config.h"
#endif
#if defined(__IMXRT1062__)
#include <Arduino.h>   // FLASHMEM, extmem_malloc / extmem_free (fall back to RAM without PSRAM), yield
#endif

#include <stdint.h>
#include <stddef.h>
#include <string.h>

// ---------------------------------------------------------------------------
//  Sizes
// ---------------------------------------------------------------------------
// Two sequencer parts with 12 tracks each:
//   tracks  0..11  SONG part (LSDJ style: chains in the song grid)
//   tracks 12..23  LIVE part (Live Sequencer style: LIVE or TAPE tracks)
#define USEQ_SONG_TRACKS           12
#define USEQ_LIVE_FIRST            12
#define USEQ_LIVE_TRACKS           12
#define USEQ_NUM_TRACKS            24
#define USEQ_NUM_LAYERS             4
#define USEQ_MAX_STEPS            128   // per pattern, length set per pattern
#define USEQ_STEPS_PER_BAR         16
#define USEQ_TICKS_PER_STEP        24   // 96 PPQN
#define USEQ_PPQN                  96
#define USEQ_MIDI_CLOCK_DIVIDER     4   // 96 PPQN -> 24 PPQN MIDI clock

// Polyphony of the sequencer: notes that sound at the same time over all
// tracks (each voice ~16 bytes of RAM1). When all are in use, the voice that
// ends first is replaced. Can be set in config.h: #define USEQ_MAX_VOICES 48
#ifndef USEQ_MAX_VOICES
#define USEQ_MAX_VOICES            32
#endif

#define USEQ_NONE                0xFF   // empty pattern / chain / row reference
#define USEQ_NUM_PATTERNS         255   // ids 0..254
// SONG / CHAIN patterns the user sees and picks: 00..99. The patterns of
// the LIVE tracks' loops and of the tape segments are taken from the top
// (254 downwards) and never show in the pattern lists.
#define USEQ_USER_PATTERNS        100
#define USEQ_NUM_CHAINS           255   // ids 0..254
#define USEQ_CHAIN_SLOTS           16
#define USEQ_SONG_ROWS            255   // rows 0..254

#define USEQ_GRID_ROWS             64   // song grid (Live Sequencer grid mode): rows
#define USEQ_TAPE_SEG_STEPS       128   // one tape segment = 8 bars = one pattern
#define USEQ_TAPE_SEGMENTS         64   // per track: 512 bars

#define USEQ_MAX_NOTES_PER_PATTERN 16384   // room for dense CC / pitch bend
#define USEQ_MAX_FX_PER_PATTERN     1024
#define USEQ_MAX_FX_PER_STEP           8

// Total note budget over all patterns (memory guard, 8 bytes per note)
#ifndef USEQ_NOTE_BUDGET
#if defined(USEQ_HOST_TEST) || defined(__linux__)
#define USEQ_NOTE_BUDGET   (1024UL * 1024UL)   // 8 MB
#else
#define USEQ_NOTE_BUDGET   (256UL * 1024UL)    // 2 MB in PSRAM
#endif
#endif

#define USEQ_RETIRE_QUEUE_LEN  64

// ---------------------------------------------------------------------------
//  Code placement
// ---------------------------------------------------------------------------
// Teensy 4: code without FLASHMEM runs from RAM1 (ITCM) and takes space
// from variables and stack. Everything except the timer path is FLASHMEM.
// Classes with methods in the class body are kept in unnamed namespaces,
// so their methods are plain local functions and FLASHMEM works for them.
#if defined(__IMXRT1062__) && defined(FLASHMEM)
#define USEQ_FLASHMEM FLASHMEM
#elif defined(USEQ_FLASHMEM_CHECK)        // PC: check where the attribute is accepted
#define USEQ_FLASHMEM __attribute__((section(".flashmem")))
#else
#define USEQ_FLASHMEM
#endif

// ---------------------------------------------------------------------------
//  Platform: critical section + allocation + short wait
//
//  The lock is only held for a few instructions (publishing a pointer and
//  a count). It is safe to use from the timer callback and the main loop.
// ---------------------------------------------------------------------------
#if defined(__IMXRT1062__) || defined(MDT_BLACKBOX)  // Teensy 4.x, Blackbox (one Cortex-M7 core)
struct UseqLock {
  uint32_t primask;
  UseqLock() { __asm__ volatile("mrs %0, primask\n cpsid i" : "=r"(primask) :: "memory"); }
  ~UseqLock() { if (!primask) __asm__ volatile("cpsie i" ::: "memory"); }
};
inline void* useq_malloc(size_t n) { return extmem_malloc(n); }
inline void  useq_free(void* p) { if (p) extmem_free(p); }
inline void  useq_wait(void) { yield(); }

#elif defined(ESP32)
#include <freertos/FreeRTOS.h>
#include <esp_heap_caps.h>
extern portMUX_TYPE useq_mux;
struct UseqLock {
  UseqLock() { portENTER_CRITICAL(&useq_mux); }
  ~UseqLock() { portEXIT_CRITICAL(&useq_mux); }
};
inline void* useq_malloc(size_t n) {
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
  return p ? p : malloc(n);
}
inline void  useq_free(void* p) { if (p) free(p); }
inline void  useq_wait(void) { vTaskDelay(1); }

#elif __has_include("useq_platform.h")           // a port's own platform: UseqLock,
#include "useq_platform.h"                        // useq_malloc / useq_free, useq_wait

#else                                             // Linux builds and host tests
#include <mutex>
#include <thread>
#include <stdlib.h>
extern std::recursive_mutex useq_mutex;
struct UseqLock {
  UseqLock() { useq_mutex.lock(); }
  ~UseqLock() { useq_mutex.unlock(); }
};
inline void* useq_malloc(size_t n) { return malloc(n); }
inline void  useq_free(void* p) { if (p) free(p); }
inline void  useq_wait(void) { std::this_thread::yield(); }
#endif
