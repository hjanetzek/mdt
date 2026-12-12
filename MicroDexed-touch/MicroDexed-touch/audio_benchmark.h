// =====================================================================
//  audio_benchmark.h - a short, fixed audio load to compare devices
//
//  Extras/Test > Audio Benchmark. The same test on the Teensy 4.1 and on
//  every port (the code is MDT's own; system_tests.cpp):
//
//    16 Dexed voices (4 notes on each of 4 instances, NUM_DEXED fewer),
//    a fixed bench voice (all 6 operators sounding, held), reverb and
//    delay sends of all instances at 50 %;
//    10 runs, alternating: "NO EFFECTS" (the plate reverb and the two
//    delays off: the main menu's REVERB / DELAYS switches) and "REVERB +
//    DELAYS" (on), 5 of each, averaged (MAX: the worst block of all).
//    Each run: 30 blocks to settle, then 100 audio blocks measured,
//    about 4 seconds in all.
//
//  Measured per block (Teensy Audio's own counter, valid on every port):
//    TIME  the audio graph's time per block (AudioProcessorUsage(): on
//          the Teensy update_all(), on a port the whole graph, on as many
//          cores as the port runs it) - what limits the device
//    LOAD  TIME of the block period (2.9 ms at 44.1 kHz, 128 samples)
//  The score: the Teensy 4.1's TIME / this device's TIME x 100 %. The
//  Teensy's values go into AUDIO_BENCH_REF_* below once measured there
//  (0: not known yet, no score shown).
//
//  Everything is put back afterwards (voices, sends, switches). The
//  sequencer must be stopped; notes played meanwhile add to the load.
// =====================================================================
#pragma once

#include <stdint.h>

// the Teensy 4.1's results (TIME per block, microseconds): the 100 %
#define AUDIO_BENCH_REF_DRY_US 1033.0f
#define AUDIO_BENCH_REF_FX_US 1270.0f

// the devices measured: a list on the SD card, each device adds (or
// renews) its own line after a run; copy the file from device to device
// to collect them, or edit it:
//   { "version": 1, "results": [ { "device": "PSRAM-CAP_TOUCH",
//     "dry_us": 1033, "fx_us": 1270 }, ... ] }
// The page shows them as bars, the score of each: the mean of
// Teensy TIME / its TIME of the two runs (the Teensy 4.1 = 100 %).
#define AUDIO_BENCH_FILE "/BENCHMARK.json"
#define AUDIO_BENCH_MAX_DEVICES 40

// the device's name in the list: a Teensy build gets its PlatformIO
// environment's custom_firmware_name (pio_scripts/pre_script.py, e.g.
// PSRAM-CAP_TOUCH), a port sets MDT_DEVICE_NAME in its build
#ifndef MDT_DEVICE_NAME
#if defined(MDT_BLACKBOX)
#define MDT_DEVICE_NAME "1010 BLACKBOX"
#elif defined(MDT_TRACKER)
#define MDT_DEVICE_NAME "POLYEND TRACKER"
#elif defined(__vita__)
#define MDT_DEVICE_NAME "PS VITA"
#elif defined(__ANDROID__)
#define MDT_DEVICE_NAME "ANDROID"
#elif defined(MDT_ZYNTHIAN_V4) || defined(MDT_CIRCLE)
#define MDT_DEVICE_NAME "RASPBERRY PI 4"
#elif defined(MDT_HOST)
#define MDT_DEVICE_NAME "LINUX PC"
#else
#define MDT_DEVICE_NAME "TEENSY 4.1"
#endif
#endif

#define AUDIO_BENCH_WARMUP_BLOCKS 30
#define AUDIO_BENCH_BLOCKS 100
#define AUDIO_BENCH_RUNS 10            // even: half of them each way, alternating; the median counts

struct audio_bench_result_t
{
  bool valid;
  float time_us[2];      // 0: no effects, 1: reverb + delays
  float time_max_us[2];
  float load_percent[2]; // TIME of the block period
  uint8_t voices;
};

struct audio_bench_entry_t
{
  char device[32];
  float dry_us, fx_us;
  bool reference;          // the Teensy 4.1's line from AUDIO_BENCH_REF_*: not in the file, never replaced
};

// the list (the file, the Teensy 4.1's line always), best first
void audio_benchmark_load(void);
uint8_t audio_benchmark_count(void);
bool audio_benchmark_list_saved(void);
uint8_t audio_benchmark_file_lines(void);   // the devices in the file (after a run: written)   // false: the file is not readable, it was left as it is
const audio_bench_entry_t& audio_benchmark_entry(uint8_t i);
float audio_benchmark_score(const audio_bench_entry_t& e);   // % of the Teensy 4.1

// start (false: not possible now, e.g. the sequencer plays)
bool audio_benchmark_start(void);
// the main loop / the page: moves the test on; true while it runs
bool audio_benchmark_poll(void);
void audio_benchmark_abort(void);
bool audio_benchmark_running(void);
const audio_bench_result_t& audio_benchmark_result(void);
// 0..100 while it runs
uint8_t audio_benchmark_progress(void);
