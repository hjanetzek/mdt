#include "system_tests.h"
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif
#include "UI.h"

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

uint8_t psram_test_dline = 7;

FLASHMEM void fill_up_with_spaces_psram()
{
  do
  {
    display.print(F(" "));
  } while (display.getCursorX() < 52 * CHAR_width_small);
}

elapsedMillis msec;

FLASHMEM void psram_test()
{
  char text1[40];
  psram_test_dline = 7;
  uint8_t size = external_psram_size;
  setCursor_textGrid_small(2, 5);
  display.setTextColor(GREEN, COLOR_BACKGROUND);
  sprintf(text1, "FOUND %d MB CHIP", size);
  display.print(text1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  if (size == 0)
    return;
#ifdef MDT_CIRCLE
  // no PSRAM chip: "PSRAM" is ordinary RAM, 0x70000000 is not ours to test
  display.print(" (RAM)");
  fill_up_with_spaces_psram();
  return;
#else
  const float clocks[4] = { 396.0f, 720.0f, 664.62f, 528.0f };
  const float frequency = clocks[(CCM_CBCMR >> 8) & 3] / (float)(((CCM_CBCMR >> 29) & 7) + 1);
  sprintf(text1, " (%03d MHz)", (int)frequency);
  display.print(text1);
  fill_up_with_spaces_psram();
#endif
  memory_begin = (uint32_t*)(0x70000000);
  memory_end = (uint32_t*)(0x70000000 + size * 1048576);
  msec = 0;
  if (!psram_check_fixed_pattern(0x5A698421))
    return;
  if (!psram_check_lfsr_pattern(2976674124ul))
    return;
  if (!psram_check_lfsr_pattern(1438200953ul))
    return;
  if (!psram_check_lfsr_pattern(3413783263ul))
    return;
  if (!psram_check_lfsr_pattern(1900517911ul))
    return;
  if (!psram_check_lfsr_pattern(1227909400ul))
    return;
  if (!psram_check_lfsr_pattern(276562754ul))
    return;
  if (!psram_check_lfsr_pattern(146878114ul))
    return;
  if (!psram_check_lfsr_pattern(615545407ul))
    return;
  if (!psram_check_lfsr_pattern(110497896ul))
    return;
  if (!psram_check_lfsr_pattern(74539250ul))
    return;
  if (!psram_check_lfsr_pattern(4197336575ul))
    return;
  if (!psram_check_lfsr_pattern(2280382233ul))
    return;
  if (!psram_check_lfsr_pattern(542894183ul))
    return;
  if (!psram_check_lfsr_pattern(3978544245ul))
    return;
  if (!psram_check_lfsr_pattern(2315909796ul))
    return;
  if (!psram_check_lfsr_pattern(3736286001ul))
    return;
  if (!psram_check_lfsr_pattern(2876690683ul))
    return;
  if (!psram_check_lfsr_pattern(215559886ul))
    return;
  if (!psram_check_lfsr_pattern(539179291ul))
    return;
  if (!psram_check_lfsr_pattern(537678650ul))
    return;
  if (!psram_check_lfsr_pattern(4001405270ul))
    return;
  if (!psram_check_lfsr_pattern(2169216599ul))
    return;
  if (!psram_check_lfsr_pattern(4036891097ul))
    return;
  if (!psram_check_lfsr_pattern(1535452389ul))
    return;
  if (!psram_check_lfsr_pattern(2959727213ul))
    return;
  if (!psram_check_lfsr_pattern(4219363395ul))
    return;
  if (!psram_check_lfsr_pattern(1036929753ul))
    return;
  if (!psram_check_lfsr_pattern(2125248865ul))
    return;
  if (!psram_check_lfsr_pattern(3177905864ul))
    return;
  if (!psram_check_lfsr_pattern(2399307098ul))
    return;
  if (!psram_check_lfsr_pattern(3847634607ul))
    return;
  if (!psram_check_lfsr_pattern(27467969ul))
    return;
  if (!psram_check_lfsr_pattern(520563506ul))
    return;
  if (!psram_check_lfsr_pattern(381313790ul))
    return;
  if (!psram_check_lfsr_pattern(4174769276ul))
    return;
  if (!psram_check_lfsr_pattern(3932189449ul))
    return;
  if (!psram_check_lfsr_pattern(4079717394ul))
    return;
  if (!psram_check_lfsr_pattern(868357076ul))
    return;
  if (!psram_check_lfsr_pattern(2474062993ul))
    return;
  if (!psram_check_lfsr_pattern(1502682190ul))
    return;
  if (!psram_check_lfsr_pattern(2471230478ul))
    return;
  if (!psram_check_lfsr_pattern(85016565ul))
    return;
  if (!psram_check_lfsr_pattern(1427530695ul))
    return;
  if (!psram_check_lfsr_pattern(1100533073ul))
    return;
  if (!psram_check_fixed_pattern(0x55555555))
    return;
  if (!psram_check_fixed_pattern(0x33333333))
    return;
  if (!psram_check_fixed_pattern(0x0F0F0F0F))
    return;
  if (!psram_check_fixed_pattern(0x00FF00FF))
    return;
  if (!psram_check_fixed_pattern(0x0000FFFF))
    return;
  if (!psram_check_fixed_pattern(0xAAAAAAAA))
    return;
  if (!psram_check_fixed_pattern(0xCCCCCCCC))
    return;
  if (!psram_check_fixed_pattern(0xF0F0F0F0))
    return;
  if (!psram_check_fixed_pattern(0xFF00FF00))
    return;
  if (!psram_check_fixed_pattern(0xFFFF0000))
    return;
  if (!psram_check_fixed_pattern(0xFFFFFFFF))
    return;
  if (!psram_check_fixed_pattern(0x00000000))
    return;
  display.setTextColor(GREEN, COLOR_BACKGROUND);
  psram_test_dline++;
  setCursor_textGrid_small(2, psram_test_dline);
  display.print(" ");
  fill_up_with_spaces_psram();
  psram_test_dline++;
  setCursor_textGrid_small(2, psram_test_dline);
  sprintf(text1, "Test ran for %lu seconds", (msec / 1000));
  display.print(text1);
  fill_up_with_spaces_psram();
  psram_test_dline++;
  setCursor_textGrid_small(2, psram_test_dline);
  display.print("All memory tests passed :-)");
  fill_up_with_spaces_psram();
  psram_memory_ok = true;
  psram_test_dline++;
  display.fillRect(1, psram_test_dline * 10, DISPLAY_WIDTH - 1, (DISPLAY_HEIGHT - (psram_test_dline * 10) - CHAR_height_small), COLOR_BACKGROUND);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM bool psram_fail_message(volatile uint32_t* location, uint32_t actual, uint32_t expected)
{
  char text1[40];
  psram_test_dline++;
  setCursor_textGrid_small(2, psram_test_dline);
  display.setTextColor(RED, COLOR_BACKGROUND);
  sprintf(text1, "Error at %lu, read %lu but expected %lu", (uint32_t)(uintptr_t)location, actual, expected);
  display.print(text1);
  fill_up_with_spaces_psram();
  psram_test_dline++;
  display.fillRect(1, psram_test_dline * 10, DISPLAY_WIDTH - 1, (DISPLAY_HEIGHT - (psram_test_dline * 10) - CHAR_height_small), COLOR_BACKGROUND);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  return false;
}

// fill the entire RAM with a fixed pattern, then check it
FLASHMEM bool psram_check_fixed_pattern(uint32_t pattern)
{
  char text1[40];
  setCursor_textGrid_small(2, psram_test_dline);
  volatile uint32_t* p;
  sprintf(text1, "testing with fixed pattern %lu", pattern);
  display.print(text1);
  fill_up_with_spaces_psram();
  for (p = memory_begin; p < memory_end; p++)
  {
    *p = pattern;
  }
  arm_dcache_flush_delete((void*)memory_begin, (uintptr_t)memory_end - (uintptr_t)memory_begin);
  for (p = memory_begin; p < memory_end; p++)
  {
    uint32_t actual = *p;
    if (actual != pattern)
      return psram_fail_message(p, actual, pattern);
  }
  psram_test_dline++;
  if (psram_test_dline > 20)
    psram_test_dline = 7;
  return true;
}

// fill the entire RAM with a pseudo-random sequence, then check it
FLASHMEM bool psram_check_lfsr_pattern(uint32_t seed)
{
  char text1[40];
  setCursor_textGrid_small(2, psram_test_dline);
  volatile uint32_t* p;
  uint32_t reg;
  sprintf(text1, "Testing pseudo-random sequence, seed=%lu", seed);
  display.print(text1);
  fill_up_with_spaces_psram();
  reg = seed;
  for (p = memory_begin; p < memory_end; p++)
  {
    *p = reg;
    for (int i = 0; i < 3; i++)
    {
      if (reg & 1)
      {
        reg >>= 1;
        reg ^= 0x7A5BC2E3;
      }
      else
      {
        reg >>= 1;
      }
    }
  }
  arm_dcache_flush_delete((void*)memory_begin, (uintptr_t)memory_end - (uintptr_t)memory_begin);
  reg = seed;
  for (p = memory_begin; p < memory_end; p++)
  {
    uint32_t actual = *p;
    if (actual != reg)
      return psram_fail_message(p, actual, reg);
    // LOG.printf_P(PSTR(" reg=%08X\n"), reg);
    for (int i = 0; i < 3; i++)
    {
      if (reg & 1)
      {
        reg >>= 1;
        reg ^= 0x7A5BC2E3;
      }
      else
      {
        reg >>= 1;
      }
    }
  }
  psram_test_dline++;
  if (psram_test_dline > 20)
    psram_test_dline = 7;
  return true;
}

// =====================================================================
//  Audio benchmark (audio_benchmark.h)
// =====================================================================
#include "audio_benchmark.h"
#include "config.h"
#include "synth_dexed.h"
#include <Audio.h>
#include <SD.h>
#include <ArduinoJson.h>
#include "template_mixer.hpp"

extern AudioSynthDexed* MicroDexed[NUM_DEXED];
extern config_t configuration;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];
extern bool fx_delays_off;
extern bool fx_reverb_off;
extern void fx_toggle_delays(void);
extern void fx_toggle_reverb(void);
extern float volume_transform(float amp);
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern bool seq_any_running(void);
extern uint8_t sd_card_internal;

// counts the blocks and takes the last block's times; it runs once per
// audio block like every object (it has no inputs and no outputs)
class AudioBenchProbe : public AudioStream
{
public:
  AudioBenchProbe(void) : AudioStream(0, NULL) { active = true; }
  virtual void update(void);

  volatile bool armed = false;
  volatile uint16_t blocks = 0;     // measured so far
  volatile uint16_t warmup = 0;     // still to skip
  float sum_time = 0, max_time = 0;
};

static AudioBenchProbe bench_probe;

void AudioBenchProbe::update(void)
{
  if (!armed) return;
  if (warmup > 0) { warmup--; return; }
  if (blocks >= AUDIO_BENCH_BLOCKS) return;
  // the last block's time of the audio graph (update_all (), or on a port
  // the graph, on as many cores as it uses)
  const float t = AudioProcessorUsage();
  sum_time += t;
  if (t > max_time) max_time = t;
  blocks = blocks + 1;
}

static audio_bench_result_t bench_result = { false, { 0, 0 }, { 0, 0 }, { 0, 0 }, 0 };
static uint8_t bench_phase = 0;          // 0 idle, else the run (1 ... AUDIO_BENCH_RUNS)
static float bench_acc_sum[2], bench_acc_max[2];   // over the runs: [0] no effects, [1] reverb + delays
static uint16_t bench_acc_blocks[2];
static float bench_run_load[2][AUDIO_BENCH_RUNS / 2 + 1];   // each run's mean load, per way
static uint8_t bench_run_count[2];
static uint8_t bench_saved_voice[NUM_DEXED][156];
static uint8_t bench_saved_reverb[NUM_DEXED], bench_saved_delay1[NUM_DEXED], bench_saved_delay2[NUM_DEXED];
static bool bench_saved_delays_off, bench_saved_reverb_off;
static const uint8_t bench_notes[4] = { 48, 55, 60, 64 };

static const float bench_block_us = 1000000.0f * AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE_EXACT;

FLASHMEM static void bench_sends(uint8_t i, float reverb, float delay1, float delay2)
{
  reverb_mixer_r.gain(i, volume_transform(mapfloat(reverb, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
  reverb_mixer_l.gain(i, volume_transform(mapfloat(reverb, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
  if (global_delay_in_mixer[0]) global_delay_in_mixer[0]->gain(i, mapfloat(delay1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));
  if (global_delay_in_mixer[1]) global_delay_in_mixer[1]->gain(i, mapfloat(delay2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));
}

FLASHMEM static void bench_set_fx(bool on)
{
  if (fx_delays_off == on) fx_toggle_delays();      // on: not off
  if (fx_reverb_off == on) fx_toggle_reverb();
}

FLASHMEM static void bench_arm(void)
{
  bench_probe.armed = false;
  bench_probe.sum_time = bench_probe.max_time = 0;
  bench_probe.blocks = 0;
  bench_probe.warmup = AUDIO_BENCH_WARMUP_BLOCKS;
  bench_probe.armed = true;
}

FLASHMEM static void bench_notes_on(bool on)
{
  for (uint8_t i = 0; i < NUM_DEXED && i < 4; i++)
    for (uint8_t n = 0; n < 4; n++)
    {
      const uint8_t dev = MIDI_DEVICE_INSTRUMENT(MIDI_INST_DEXED + i);   // exactly this instance
      if (on) handleNoteOn(1, bench_notes[n], 100, dev);
      else handleNoteOff(1, bench_notes[n], 0, dev);
    }
}

// while it runs the bench voices are barely audible: 2 % of each instance's
// volume (its output scaled: the load is the same), so is what they send to
// the reverb and the delays, and their tails after
#define AUDIO_BENCH_VOLUME 0.02f
static float bench_saved_gain[NUM_DEXED];

FLASHMEM static void bench_restore(void)
{
  bench_probe.armed = false;
  bench_notes_on(false);
  for (uint8_t i = 0; i < NUM_DEXED; i++)
  {
    MicroDexed[i]->notesOff();
    MicroDexed[i]->setGain(bench_saved_gain[i]);
    MicroDexed[i]->loadVoiceParameters(bench_saved_voice[i]);
    MicroDexed[i]->doRefreshVoice();
    bench_sends(i, bench_saved_reverb[i], bench_saved_delay1[i], bench_saved_delay2[i]);
  }
  if (fx_delays_off != bench_saved_delays_off) fx_toggle_delays();
  if (fx_reverb_off != bench_saved_reverb_off) fx_toggle_reverb();
  bench_phase = 0;
}

// ---- the list of devices (AUDIO_BENCH_FILE) --------------------------------

static audio_bench_entry_t bench_list[AUDIO_BENCH_MAX_DEVICES];
static uint8_t bench_count = 0;
static bool bench_list_readable = true;   // false: the file is there but not readable, it is not overwritten
static uint8_t bench_file_lines = 0;     // the devices in the file (read, then written)

FLASHMEM float audio_benchmark_score(const audio_bench_entry_t& e)
{
  if (e.dry_us <= 0 || e.fx_us <= 0) return 0;
  return 50.0f * (AUDIO_BENCH_REF_DRY_US / e.dry_us + AUDIO_BENCH_REF_FX_US / e.fx_us);
}

// a measured line: a device's line is replaced by its new result, the
// reference line is never matched
FLASHMEM static void bench_list_put(const char* device, float dry, float fx, bool reference = false)
{
  uint8_t i = 0;
  while (i < bench_count && (reference || bench_list[i].reference || strcmp(bench_list[i].device, device) != 0)) i++;
  if (i == bench_count)
  {
    if (bench_count >= AUDIO_BENCH_MAX_DEVICES) return;
    bench_count++;
  }
  snprintf(bench_list[i].device, sizeof bench_list[i].device, "%s", device);
  for (char* c = bench_list[i].device; *c; c++)
    if (*c == '"' || *c == '\\' || *c < ' ') *c = '_';
  bench_list[i].dry_us = dry;
  bench_list[i].fx_us = fx;
  bench_list[i].reference = reference;
}

FLASHMEM static void bench_list_sort(void)
{
  for (uint8_t a = 0; a + 1 < bench_count; a++)
    for (uint8_t b = a + 1; b < bench_count; b++)
      if (audio_benchmark_score(bench_list[b]) > audio_benchmark_score(bench_list[a]))
      {
        audio_bench_entry_t t = bench_list[a];
        bench_list[a] = bench_list[b];
        bench_list[b] = t;
      }
}

// the file is read line by line (one small JSON object at a time) and written
// directly: no large buffer, nothing on the heap
FLASHMEM static int bench_skip_blanks(File& f)
{
  int c;
  while ((c = f.peek()) == ' ' || c == '\n' || c == '\r' || c == '\t' || c == ',') f.read();
  return c;
}

FLASHMEM void audio_benchmark_load(void)
{
  bench_count = 0;
  bench_file_lines = 0;
  bench_list_readable = true;
  if (sd_card_internal > 0 && SD.exists(AUDIO_BENCH_FILE))
  {
    bench_list_readable = false;
    File f = SD.open(AUDIO_BENCH_FILE);
    if (!f)
      LOG.printf("AUDIO BENCHMARK: %s not opened, it is not overwritten\n", AUDIO_BENCH_FILE);
    else
    {
      // to the list: the first '[' (in "results": [ ... ])
      int c;
      while ((c = f.read()) >= 0 && c != '[') ;
      bool ok = (c == '[');
      while (ok)
      {
        c = bench_skip_blanks(f);
        if (c == ']') break;                   // the end of the list
        if (c != '{') { ok = false; break; }
        StaticJsonDocument<256> e;
        const DeserializationError err = deserializeJson(e, f);
        if (err) { ok = false; break; }
        const char* device = e["device"] | "";
        const float dry = e["dry_us"] | 0.0f, fx = e["fx_us"] | 0.0f;
        // (older versions saved the reference line too: not a measurement)
        const bool old_reference = strcmp(device, "TEENSY 4.1") == 0 && (int)dry == (int)AUDIO_BENCH_REF_DRY_US
                                   && (int)fx == (int)AUDIO_BENCH_REF_FX_US;
        if (device[0] && dry > 0 && fx > 0 && !old_reference)
        {
          bench_list_put(device, dry, fx);
          bench_file_lines++;
        }
      }
      f.close();
      if (ok)
        bench_list_readable = true;
      else
        LOG.printf("AUDIO BENCHMARK: %s not readable after %d lines, it is not overwritten\n", AUDIO_BENCH_FILE, bench_file_lines);
    }
  }
  LOG.printf("AUDIO BENCHMARK: %d lines read from %s, this device: %s\n", bench_file_lines, AUDIO_BENCH_FILE, MDT_DEVICE_NAME);
  bench_list_put("TEENSY 4.1 REFERENCE", AUDIO_BENCH_REF_DRY_US, AUDIO_BENCH_REF_FX_US, true);   // always
  bench_list_sort();
}

FLASHMEM static void bench_list_save(void)
{
  if (sd_card_internal == 0 || !bench_list_readable) return;
  SD.remove(AUDIO_BENCH_FILE);
  File f = SD.open(AUDIO_BENCH_FILE, FILE_WRITE);
  if (!f)
  {
    LOG.printf("AUDIO BENCHMARK: %s not written\n", AUDIO_BENCH_FILE);
    return;
  }
  char line[96];
  f.print("{\n  \"version\": 1,\n  \"results\": [\n");
  uint8_t n = 0;
  for (uint8_t i = 0; i < bench_count; i++)
    if (!bench_list[i].reference) n++;
  bench_file_lines = 0;
  for (uint8_t i = 0; i < bench_count; i++)
  {
    if (bench_list[i].reference) continue;           // from the firmware, not the file
    bench_file_lines++;
    snprintf(line, sizeof line, "    { \"device\": \"%s\", \"dry_us\": %d, \"fx_us\": %d }%s\n", bench_list[i].device,
             (int)(bench_list[i].dry_us + 0.5f), (int)(bench_list[i].fx_us + 0.5f), bench_file_lines < n ? "," : "");
    f.print(line);
  }
  f.print("  ]\n}\n");
  f.close();
  LOG.printf("AUDIO BENCHMARK: %d lines written to %s\n", bench_file_lines, AUDIO_BENCH_FILE);
}

FLASHMEM uint8_t audio_benchmark_file_lines(void) { return bench_file_lines; }
FLASHMEM bool audio_benchmark_list_saved(void) { return sd_card_internal > 0 && bench_list_readable; }
FLASHMEM uint8_t audio_benchmark_count(void) { return bench_count; }
FLASHMEM const audio_bench_entry_t& audio_benchmark_entry(uint8_t i) { return bench_list[i < bench_count ? i : 0]; }

FLASHMEM bool audio_benchmark_start(void)
{
  if (bench_phase != 0 || seq_any_running()) return false;
  bench_saved_delays_off = fx_delays_off;
  bench_saved_reverb_off = fx_reverb_off;
  for (uint8_t i = 0; i < NUM_DEXED; i++)
  {
    MicroDexed[i]->getVoiceData(bench_saved_voice[i]);
    bench_saved_reverb[i] = configuration.fx.reverb_send[i];
    bench_saved_delay1[i] = configuration.fx.delay_level1[i];
    bench_saved_delay2[i] = configuration.fx.delay_level2[i];
    // the bench voice: the init voice with all 6 operators at level 80,
    // algorithm 32 (all carriers); it holds (sustain 99)
    MicroDexed[i]->notesOff();
    MicroDexed[i]->loadInitVoice();
    for (uint8_t op = 0; op < 6; op++)
      MicroDexed[i]->setVoiceDataElement(op * 21 + DEXED_OP_OUTPUT_LEV, 80);
    MicroDexed[i]->setVoiceDataElement(DEXED_VOICE_OFFSET + DEXED_ALGORITHM, 31);
    MicroDexed[i]->doRefreshVoice();
    bench_saved_gain[i] = MicroDexed[i]->getGain();
    MicroDexed[i]->setGain(bench_saved_gain[i] * AUDIO_BENCH_VOLUME);
    bench_sends(i, (REVERB_SEND_MIN + REVERB_SEND_MAX) / 2, (DELAY_LEVEL_MIN + DELAY_LEVEL_MAX) / 2,
                (DELAY_LEVEL_MIN + DELAY_LEVEL_MAX) / 2);
  }
  bench_result.valid = false;
  bench_result.voices = (NUM_DEXED < 4 ? NUM_DEXED : 4) * 4;
  for (uint8_t k = 0; k < 2; k++)
  {
    bench_acc_sum[k] = bench_acc_max[k] = 0;
    bench_acc_blocks[k] = 0;
    bench_run_count[k] = 0;
  }
  bench_set_fx(false);
  bench_notes_on(true);
  bench_phase = 1;
  bench_arm();
  return true;
}

FLASHMEM bool audio_benchmark_poll(void)
{
  if (bench_phase == 0) return false;
  if (bench_probe.blocks < AUDIO_BENCH_BLOCKS) return true;
  // the runs alternate: odd ones no effects, even ones reverb + delays
  const uint8_t k = (bench_phase - 1) & 1;
  bench_acc_sum[k] += bench_probe.sum_time;
  bench_acc_blocks[k] += bench_probe.blocks;
  if (bench_probe.max_time > bench_acc_max[k]) bench_acc_max[k] = bench_probe.max_time;
  if (bench_run_count[k] < AUDIO_BENCH_RUNS / 2 + 1 && bench_probe.blocks > 0)
    bench_run_load[k][bench_run_count[k]++] = bench_probe.sum_time / bench_probe.blocks;
  if (bench_phase < AUDIO_BENCH_RUNS)
  {
    bench_phase++;
    bench_set_fx(((bench_phase - 1) & 1) != 0);
    bench_arm();
    return true;
  }
  for (uint8_t r = 0; r < 2; r++)
  {
    // the median of the runs: a run disturbed by something else (the
    // display, the SD card, on a port the system) does not count
    float load;
    const uint8_t c = bench_run_count[r];
    if (c > 0)
    {
      float v[AUDIO_BENCH_RUNS / 2 + 1];
      for (uint8_t i = 0; i < c; i++) v[i] = bench_run_load[r][i];
      for (uint8_t a = 1; a < c; a++)
        for (uint8_t b = a; b > 0 && v[b] < v[b - 1]; b--) { const float t = v[b]; v[b] = v[b - 1]; v[b - 1] = t; }
      load = (c & 1) ? v[c / 2] : (v[c / 2 - 1] + v[c / 2]) / 2.0f;
    }
    else
      load = bench_acc_sum[r] / (bench_acc_blocks[r] ? (float)bench_acc_blocks[r] : 1.0f);
    bench_result.load_percent[r] = load;
    bench_result.time_us[r] = load * bench_block_us / 100.0f;
    bench_result.time_max_us[r] = bench_acc_max[r] * bench_block_us / 100.0f;
  }
  bench_restore();
  bench_result.valid = true;
  // this device into the list (the Teensy 4.1 measures its own reference)
  audio_benchmark_load();
  bench_list_put(MDT_DEVICE_NAME, bench_result.time_us[0], bench_result.time_us[1]);
  bench_list_sort();
  bench_list_save();
  LOG.printf("AUDIO BENCHMARK (%d voices): no effects %d us (%d.%d %%), reverb+delays %d us (%d.%d %%)\n",
             bench_result.voices,
             (int)(bench_result.time_us[0] + 0.5f), (int)bench_result.load_percent[0], (int)(bench_result.load_percent[0] * 10) % 10,
             (int)(bench_result.time_us[1] + 0.5f), (int)bench_result.load_percent[1], (int)(bench_result.load_percent[1] * 10) % 10);
  return false;
}

FLASHMEM void audio_benchmark_abort(void)
{
  if (bench_phase != 0) bench_restore();
}

FLASHMEM bool audio_benchmark_running(void) { return bench_phase != 0; }
FLASHMEM const audio_bench_result_t& audio_benchmark_result(void) { return bench_result; }

FLASHMEM uint8_t audio_benchmark_progress(void)
{
  if (bench_phase == 0) return bench_result.valid ? 100 : 0;
  const unsigned done = (bench_phase - 1) * AUDIO_BENCH_BLOCKS + bench_probe.blocks;
  return (uint8_t)(done * 100 / (AUDIO_BENCH_RUNS * AUDIO_BENCH_BLOCKS));
}
