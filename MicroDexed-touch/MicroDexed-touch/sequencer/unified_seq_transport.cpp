// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_transport.cpp : timer, transport, MIDI clock
// ============================================================================
#include "sequencer/unified_seq_config.h"


#include "sequencer/unified_seq_transport.h"
#include "sequencer/unified_seq_output.h"
#include "sequencer/unified_seq_record.h"
#include "sequencer/unified_seq_input.h"      // useq_tape_rec_sync
#include "lxr_drums/lxrdrums.h"             // lxrdrums_set_tempo()
#include <TeensyTimerTool.h>
using namespace TeensyTimerTool;

// The sequencer plays from the firmware's sequencer interrupt timer
// (sequencer_timer, MicroDexed-touch.ino), the timer the old LSDJ sequencer
// ran on. The Ambient Garden uses the same timer, but only on its own page:
// when the garden starts it stops the sequencer first (handleStart()), and
// before the sequencer takes the timer the garden is stopped
// (seq_timer_claim(), seq_shared.cpp). So the timer always has one owner.
extern PeriodicTimer sequencer_timer;
#define useq_timer sequencer_timer
extern void seq_timer_claim(void);

static bool     useq_timer_on = false;
static uint32_t useq_timer_period = 0;
static uint32_t useq_clock_last_us = 0;
static uint32_t useq_clock_interval_us = 0;   // smoothed, per 24 PPQN clock

static void useq_timer_cb() {
  useqEngine.tick();
}

USEQ_FLASHMEM static void useq_timer_begin(uint32_t periodUs) {   // main loop (start, tempo, MIDI clock)
  if (!useq_timer_on) seq_timer_claim();        // the Ambient Garden stops first
  if (periodUs < 200) periodUs = 200;
  useq_timer_period = periodUs;
  useq_timer.begin(useq_timer_cb, periodUs);    // also retimes a running timer
  useq_timer_on = true;
}

static void useq_timer_end() {
  if (useq_timer_on) {
    useq_timer.stop();
    useq_timer_on = false;
  }
}

// slave: run a little faster than the incoming clock, the engine's clock
// budget holds it back so it never runs ahead
static uint32_t useq_slave_period() {
  if (useq_clock_interval_us == 0) return useqEngine.tickPeriodUs();
  return (useq_clock_interval_us * 9) / (10 * USEQ_MIDI_CLOCK_DIVIDER);
}

// ---------------------------------------------------------------------------
FLASHMEM void useq_setup() {
  static bool done = false;          // safe to call from setup() and the page
  if (done) return;
  if (!useqStore.begin()) return;
  useqEngine.begin(&useqStore, useq_firmware_output());
  useqRecorder.begin(&useqStore, &useqEngine);
  done = true;
}

void useq_loop() {
  useqEngine.service();
  useqRecorder.service();
  useq_tape_rec_sync();          // REC off: no TAPE stays in REC
  if (useq_timer_on && !useqEngine.isRunning()) useq_timer_end();   // song ended itself
}

FLASHMEM bool useq_start(uint8_t fromRow, uint8_t countInBars) {
  useq_timer_end();
  if (!useqEngine.start(fromRow, countInBars)) return false;
  useq_timer_begin(useqEngine.clockMode() == USEQ_CLOCK_SLAVE ? useq_slave_period()
    : useqEngine.tickPeriodUs());
  return true;
}

FLASHMEM bool useq_start_pattern(uint8_t track, uint8_t pattern) {
  useq_timer_end();
  if (!useqEngine.startPattern(track, pattern)) return false;
  useq_timer_begin(useqEngine.clockMode() == USEQ_CLOCK_SLAVE ? useq_slave_period()
    : useqEngine.tickPeriodUs());
  return true;
}

FLASHMEM void useq_stop() {
  useqRecorder.stop();          // close held notes while the position is known
  useq_timer_end();
  useqEngine.stop();
}

bool useq_running() {
  return useqEngine.isRunning();
}

FLASHMEM void useq_set_bpm(float bpm) {
  useqEngine.setBpm(bpm);
#ifdef LXR_DRUMS
  lxrdrums_set_tempo(useqEngine.bpm());   // the LXR Drums' LFO sync
#endif
  if (useq_timer_on && useqEngine.clockMode() != USEQ_CLOCK_SLAVE)
    useq_timer_begin(useqEngine.tickPeriodUs());
}

float useq_get_bpm() {
  return useqEngine.bpm();
}

FLASHMEM void useq_set_clock_mode(UseqClockMode mode) {
  if (useqEngine.isRunning()) useq_stop();
  useqEngine.setClockMode(mode);
  useq_clock_last_us = 0;
  useq_clock_interval_us = 0;
}

// ---------------------------------------------------------------------------
//  Incoming MIDI realtime
// ---------------------------------------------------------------------------
void useq_midi_clock_in() {
  useq_clock_in_n(1);
}

// n clocks (24 PPQN) at once: the external CV clock input sends one edge
// for several MIDI clocks
USEQ_FLASHMEM void useq_clock_in_n(uint8_t n) {
  if (useqEngine.clockMode() != USEQ_CLOCK_SLAVE || n == 0) return;

  const uint32_t now = micros();
  if (useq_clock_last_us) {
    const uint32_t iv = (now - useq_clock_last_us) / n;
    if (iv > 2000 && iv < 250000) {                 // 10..1250 BPM
      useq_clock_interval_us = useq_clock_interval_us
        ? (useq_clock_interval_us * 3 + iv) / 4
        : iv;
      useqEngine.setBpm(60000000.0f / (float)(useq_clock_interval_us * 24));
    }
  }
  useq_clock_last_us = now;

  for (uint8_t i = 0; i < n; i++) useqEngine.midiClockIn();

  if (useq_timer_on) {
    const uint32_t p = useq_slave_period();
    const uint32_t diff = (p > useq_timer_period) ? p - useq_timer_period : useq_timer_period - p;
    if (diff * 33 > useq_timer_period) useq_timer_begin(p);   // > 3 % change
  }
}

void useq_midi_start_in() {
  if (useqEngine.clockMode() != USEQ_CLOCK_SLAVE) return;
  useq_start(0);
}

void useq_midi_continue_in() {
  if (useqEngine.clockMode() != USEQ_CLOCK_SLAVE) return;
  if (!useqEngine.isRunning()) useq_start(useqEngine.row());
}

void useq_midi_stop_in() {
  if (useqEngine.clockMode() != USEQ_CLOCK_SLAVE) return;
  useq_stop();
}
