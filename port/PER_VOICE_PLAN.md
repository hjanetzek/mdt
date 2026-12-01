# Per-voice rendering of synth plugins: plan

Status (2026-12-01): step 2 done (the API, the serial path, J6 split; details under step 2); step 3 next. Goal: one heavy synth plugin on several cores. Today a plugin's `render()` renders all its voices for a block in one call, so a plugin slot is one task on one core (`PLUGIN_PLAN.md`, `LINUX_BUILD_PLAN.md` "Audio threads"). Background, sources and numbers: `MULTICORE_OSCAIRN_NOTES.md` (Oscairn's multicore work, AMYboard's per-voice "API v6", tulipcc's review); this plan is its section 4 with the review's corrections.

Like all features: the plugin API and the plugins in MDT (`MicroDexed-touch/`), Teensy-compatible (one core: the same code runs serially there); the scheduler in the port (`port/addon/teensyaudio/AudioStream.cpp`).

## Why, and when it pays

- The tail/next-block overlap made the shared mixers, delays, reverb and compressor (the tail, 0.67 ms of a 2.9 ms block on the S3) the bound of a block; tasks below it run in parallel already. J6 (six voices, about 0.3 ms per block on a Cortex-A7, estimated) doesn't profit.
- A single plugin above about 0.7-1 ms per block on the A7 becomes the critical path: OB-Xf, Prophet VS, the ROM engines (`PLUGIN_PLAN_PICOVINTAGE.md`), a Rings port (as AMYboard did), later Dexed and LXR through the same interface. Split over 3 threads about 2.2x on that task (AMYboard: split = 52 % of serial on 2 cores with 4 Rings voices).
- A single voice (polyphony 1) can't split: the gain is for polyphonic engines.

## The API (MDT_PLUGIN_API 3, additive)

After AMYboard v6, with one change: **the parts are the voices, and the host packs them into work items by measured cost.** The output depends only on the voice order, never on the grouping or the threads.

```c
  // optional voice parts (all set, or max_parts = 0: render() only)
  uint8_t max_parts;        // the polyphony
  uint8_t part_channels;    // scratch channels per part (J6: 1, mono before its chorus)
  uint8_t (*begin)(void *inst, uint16_t frames);
      // serial, audio thread, after the block's events: everything shared and
      // stateful (voice planning, arpeggiator ticks as voice start / stop
      // samples, glide targets), every per-sample value the voices read
      // (LFO, pitch bend: into read-only block buffers), silence. Returns k
      // active parts (0: silent, nothing transmitted).
  void (*part)(void *inst, uint8_t p, float *const *scratch, uint16_t frames);
      // any thread, any order, concurrently: reads only what begin wrote and
      // part p's own state; writes only part p's state and scratch[c][0..frames)
      // (per-voice filter, VCA, voice noise included).
  bool (*mix)(void *inst, float *const *const *scratch, uint8_t k,
              int16_t *l, int16_t *r, uint16_t frames);
      // serial: sums parts 0..k-1 in that order into a zeroed accumulator,
      // then everything on the sum (HPF, chorus, hiss, DC blocker, limiter,
      // master), int16. false: silent.
```

Rules (into `plugin_api.h`):
- **One code path:** for a plugin with parts, `AudioPluginSlot::update()` never calls `render()`; on the Teensy and with one thread it runs `begin`, `part(0..k-1)` in order, `mix`. The scratch is the slot's (`max_parts x part_channels x 128` floats, allocated at selection; RAM2 / DMAMEM on the Teensy: 3 KB for a J6 slot). So the Teensy, one thread and N threads give the same output.
- **Part p is voice slot p** (the order fixed); voice allocation only in `note_on` / `note_off` / `begin`.
- **Nothing two voices write is shared:** no shared random state, scratch buffer, or static cache in DSP helpers (a wavetable's "last index", `static` locals in oscillator code); each voice its own noise / RNG state (voice 0 may keep the original, so polyphony 1 sounds as before). Voices may read parameters `set_param` writes: it runs with the audio held off.
- **Floating point:** 1-vs-N identity needs nothing special (the same binary on every thread, the mix in a fixed order). Strict FP (`-ffp-contract=off`) only where the Teensy must equal the ports, or a port must equal the upstream engine (cross-architecture parity); relaxed FP is faster (AMYboard: 8-20 %, inaudible). Decide per plugin.
- **No deadline in the plugin's sight:** a part always completes (below).

## The scheduler (port)

- **Discovery without ifdefs in MDT:** the port's `AudioStream` gets virtuals with defaults (`begin_parts()` returning k, 0 = not split; `update_part(p)`; `join_parts()`); MDT's `AudioPluginSlot` defines methods of the same signatures without `override` (overriding on the port, plain methods its `update()` calls on the Teensy); a port-side `static_assert` or test against signature drift.
- **Partition:** a splittable object is the first of its task (a plugin slot has no inputs); its task becomes voice items plus a join running the task's remaining objects (the slot's transmit, its meters, the mono sum).
- **A block:** wake the helpers first, then `begin_parts()` per split task on the audio thread (the wake latency hides the planning); pack the k parts into items by their last cost (refreshed every 64 blocks, off the critical path; longest first, about total / (2 x threads) per item, no item below the hand-off cost); publish them with today's tasks on the same ticket word (the audio thread claims too, a single item stays on the audio thread); a per-task counter, and the thread finishing the last item runs the join (by CAS on a join word): no extra barrier.
- **No silence policy** (tulipcc's review): AMYboard mixes a late part as silence because it is hard real-time per 32-frame block; MDT renders 7.5 blocks per 960-frame period into a buffer, so a part late within a block is absorbed by the period's slack. The join always waits for all parts; lateness is counted (diagnostics); a guard, if needed, per period (a period projected past its deadline turns the task serial for the next periods). Output identical whatever the timing; the audio lock's rule (a part done before `update_all()` releases it) holds by construction.
- **The overlap** stays: block k+1's `begin_parts()` at the pre-render publish, its items during block k's tail like any task; the join's transmits into the tail through the existing pending slots.
- **Worth gate:** split only with threads > 1, k > 1 and (task cost - largest part) >= W (Oscairn's rule, W about 30 us on the desktop; measure on the A7).
- **Circle:** core 3 only: 2 items at most until core 2 helps.

## Steps

1. **General scheduler improvements first** (they help every load; `MULTICORE_OSCAIRN_NOTES.md` section 3, `LINUX_BUILD_PLAN.md` "next steps"). **Done 2026-12-01 on the desktop** (branch `overlap`; details, tests and numbers in `LINUX_BUILD_PLAN.md` "next steps", "general scheduler improvements"): FP bits per claimed item (Circle: core 3 restores its own), `tests/host/threads_identity.sh` (a script, not a `.sim`: it needs two MDT runs; 1 = 2 = 3 threads over 60 s of tails, the 16-bit output makes FTZ itself invisible there), the worth gate (W = 30 us, `--audio-gate` / `audiothreads gate`), PM QoS and THP off (Linux front end), claim word / counters on own lines, claim order from i x items / threads (at most 32 items now), pinning `--audio-cpus` **by request only** (default unpinned until measured on the phones). Desktop: playing unchanged within the noise; at idle the gate costs (65 -> 75 us per block: with the overlap the idle tasks hide behind the tail, and they sum to about W here), so W must be measured on the A7 before it stays at 30 (gate 0 / 30 / 100 / 300 at idle and K=8 / 15; maybe a lower bar for pre-renders). Left for the phones: those measurements, postmarketOS's `/dev/cpu_dma_latency` permission, the thread default, and whether `--audio-cpus auto` helps. The items:
   - flush-to-zero / default-NaN bits set explicitly in every helper (Circle: per core) as the audio thread has them; a decaying-tail case in a threads-identity `.sim` (a release tail rendered with 1 and 3 threads, compared);
   - the worth gate on waking the helpers (only when at least ~30 us would leave the audio thread);
   - `/dev/cpu_dma_latency` = 0 while audio runs (Oscairn: an A53 worker's wake from deep idle 330-400 us -> 32-64 us; check postmarketOS's permissions), transparent huge pages off for MDT (`prctl`; Oscairn: 5-23 ms stalls every 10 s);
   - the affinity-friendly claim order (helper i starts at item i x items / threads), the ticket word and the done counter on separate cache lines; pinning the audio threads to CPU1-3 at one SCHED_FIFO priority (CPU0 takes the IRQs on the Exynos phones).
   - Measure on the S5 mini / S3; then revisit the thread default (3, set 2026-12-01).
2. **The API and the serial path, J6 as the first user** (correctness, not speed): the descriptor fields, `AudioPluginSlot::update()`'s serial begin / parts / mix, J6 split (below); a test aid `plugin split S off|on|reverse|threads N`; the identity `.sim`: a J6 chord serial = split = reversed = 2 / 3 threads, bit-exact (`--null-manual` recordings as in the overlap's check), plus guard floats after each scratch channel and a TSan run with reversed parts. Teensy: both environments build (with `-D SYNTH_PLUGINS`), the scratch in RAM2. **Done 2026-12-01** (MDT branch `overlap`, commits "Synth plugins: voice parts", "test aid plugin split", "J6: voice parts"):
   - **API** (`plugin_api.h`) as above; `MDT_PLUGIN_API` 3, `plugin_select()` loads API 2 and 3 (`MDT_PLUGIN_API_MIN`); a descriptor with `max_parts` but a missing field or `part_channels` 0 is refused ("VOICE PARTS INCOMPLETE"). The rules are in `plugin_api.h`'s list. New: the instance memory is 64-byte aligned (`MDT_PLUGIN_ALIGN`; `extmem_malloc(size + 63)`), needed for `alignas(64)` voices in a placement-new'd instance.
   - **Slot** (`plugins.h/.cpp`): `update()` = `begin_parts()` (returns k; 0: nothing to split: render(), silence or empty, the block is then already rendered), `update_part(p)` for p < k, `join_parts()` (guard check, `mix`, stats, transmits): plain methods, so step 3 overrides them on the port. Scratch: one `malloc()` per slot at selection (RAM2 on the Teensy), freed after the swap on change / empty: the pointers (`scratch[p][c]`), then each channel's 128 floats between guards of 16 floats (64 bytes: a cache line, so two parts never write one line); J6: 6 x 576 + 64 + pointers = about 3.6 KB. The guards are checked in every `join_parts()` (about 100 word compares), a hit counted (`guard=` in the status) and the guard rewritten; checked by hand with a J6 part writing one float past its channel (`guard` counts each block).
   - **Test aid** (`plugins_command()`, so both ports have it): `plugin split S on|off|reverse` (`off`: render(), `reverse`: the parts k-1..0); the slot status ends `split=MODE parts=K/MAX guard=N` (K: the last block's). `threads N` is left for step 3 (the scheduler isn't there yet), TSan too (no thread touches a part yet).
   - **J6:** see "What J6 changes" (done). **Bit identity:** split = reversed = render() bit for bit, arpeggiator off (6 parts) and on (1 part, inline), with the chorus: `tests/host/plugin_split.sh` (a script like `threads_identity.sh`: separate `--null-manual` recordings; 7 s each, 6-note chord, 2 s held, release). Also with an FMA build (`-march=x86-64-v3`), so no strict FP: `JunoVoice::process()` is not inlined into `processFloat()` on any target (x86-64 GCC, aarch64 Circle GCC 15.2, Teensy `-Os`: checked in the disassembly), so `out * a` is rounded at the return before the sum, as in the split's scratch. Should a compiler inline it some day, `processFloat()` could fuse `sum += out * a` on FMA targets and `off` would differ from `on` in the last bits (on = reverse = N threads stays exact); `-ffp-contract=off` for `juno.cpp` would then restore it.
   - **Tests:** `MDT_TEST_PORT=5153 tests/host/run.sh` 14 / 14 with the default threads, with `MDT_AUDIO_THREADS=1` and with `MDT_NULL_PERIOD=480:48000`; `tests/host/plugin_split.sh` (off = on = reverse, arp off and on, guard=0) with 1 and with 3 threads (the slot is one task either way in this step); `threads_identity.sh` 1 = 3 threads (ftz 1 / gate 0, ftz 0 / gate 30) with the J6 now split. The guard check found nothing in any run.
   - **Teensy** (`teensy-build.sh -f "-D SYNTH_PLUGINS"`, how J6 builds there): psram-capacitive RAM1 variables 228448 -> 228640, code 208680 -> 209928 (the slot's three steps and the guard check run in the audio interrupt: RAM1; J6's new engine functions too, like the rest of the engine, which isn't `FLASHMEM` yet), free for local variables 66464 -> 66272; RAM2 static unchanged (249792; the scratch is malloc'd at selection: about 3.6 KB per J6 slot); progmem_capacitive 55008 -> 54816 free, RAM2 unchanged. Without `SYNTH_PLUGINS` both environments unchanged (115136 / 103680 free).
   - **Desktop cost:** `audioprof`, one audio thread, six held J6 voices, 4 alternating 6 s windows each: `AudioPluginSlot` (J6 plus the slot's stats) off (render()) 31.8 us per block (31.1-32.6), on (begin / 6 parts / mix, the guard check included) 30.7 us (30.2-31.3): the split costs nothing, about 3 % less (each voice's loop runs alone over the block instead of six voices interleaved per sample).
   - **Circle:** `make -C port/addon/arduino`, `teensyaudio`, `synthdexed`, `port/app/mdt` build (kernel8-rpi4.img), not run on the Pi.
3. **The scheduler's voice items and join** (port): partition, packing, the join, the overlap's pre-render, the worth gate; host tests with 1-3 threads, TSan, desktop measurements; the S5 mini.
4. **The first heavy plugin with parts:** a Rings port (AMYboard's `tulip/amyboard/dsp/mi/modal_res.cc` split is the template), or OB-Xf / VS from PicoVintageSynthCollection; measure the split's gain on the A7 against the tail bound.
5. **Later:** the built-in heavy engines through the same interface (Dexed's voices, LXR's voices vs. its FX bus), once they are plugins (`ENGINES_PLAN.md` step 6).

## What J6 changes (step 2, done 2026-12-01)

`third-party/Synth_J6/src/juno/juno.cpp` `processFloat()` is sample-outer, voice-inner: per sample the arpeggiator tick, `lfo_.process()`, the sum of 6 `voice_[v].process(vp_, lfo)`, then decimation, HPF, hiss, volume; chorus and limiter per chunk.
- `begin`: the LFO for the block into `lfo_buf[128]` (its state stays serial), silence, k = 6 (or the highest active voice + 1); while the arpeggiator runs, first k = 1 (inline) - later its ticks planned as voice start / stop samples in `begin`.
- `part(v)`: `scratch[0][i] = voice_[v].process(vp_, lfo_buf[i])`.
- `mix`: the sum in voice order from 0.0f, then the existing chain and `to_int16`.
- `alignas(64)` on `JunoVoice` (no two cores write one cache line); each voice's noise state its own (it is: `juno_voice.h`); check the DCO / filter / envelope headers for statics; TSan with reversed parts.
- J6's output against today's (the per-voice sum from 0.0f equals today's per-sample sum unless the compiler fused `out * a` into it): compare once; strict FP for J6 only if exact identity with the current version is wanted.
- **As done:** `Juno::processBegin()` / `processPart()` / `processMix()` (`third-party/Synth_J6`, marked "MDT:"; `processFloat()` unchanged, J6's `render()` keeps it). k = 6 always while sounding, not "highest active voice + 1": `JunoVoice::process()` of an idle voice still advances its gate contour (`amp_`, VCA gate mode) and the cost of an idle voice is small (the envelope and a return), so skipping voices would change the state against render(). While the arpeggiator runs k = 1 and part 0 is `processFloat()`'s loop up to the sum (arp tick, LFO, all voices): its steps retrigger the LFO (`lfoAuto_`) within the block. `processMix()` does the sum, then the post-sum per-sample chain over the whole block, then the chorus / DC / master / limiter per 16-frame chunk as before (each stage keeps its own state in sample order, so the result is the same). `alignas(64)` on `JunoVoice`.
- **Statics and shared writes** (DCO, filter, envelope, DSP, voice, FX headers): the only writable static is `JunoFilter::table_` / `tableSr_` (the cutoff table, `juno_filter.h`), written by `buildTable()` from `JunoFilter::init()` (`setSampleRate()`, i.e. `create()`), early-out when the rate is unchanged, read-only in `setCutoffOct()`: safe for parts; strictly it breaks the plugin rule "no writable globals" (a second J6 created while another renders writes nothing: same rate). The other statics are `const` tables (`kJunoVcfDepth`, `kHz`, `kOct`, `kSeeds`, ...). Each voice has its own `JunoNoise` (`hiss_`) and DCO seed; `vp_` is written only by `setParameter()` (audio held off). The shared `lfo_`, `hiss_`, `dec_`, `hpf_`, `chorus_`, `dcL_/dcR_`, `arp_` are touched only in begin / mix (and in the inline part 0).

## Open questions

- W (the worth gate): measured on the S5 mini (r112): idle work on the A7 is above 100 us, so W = 30 / 100 never close the gate there (neutral); 300 closes it at idle (helpers 10 % -> 2-4 % of a core, playing unchanged). W stays 30; 300 is the battery option. PM QoS needs a udev rule on postmarketOS (root:root 0600); pinning: no difference. Hand-off cost on the A7 for step 3: still to measure.
- Upstream MDT: settled (2026-12-01): the maintainer is interested in optimized ports, so the API fields (step 2) and J6's split go upstream with the rest of the plugin work; the Teensy keeps the serial path with identical output.
- The zero-API alternative (two slots of one plugin on a channel, notes split between them) gives slot-level parallelism today but doubles the shared FX; not planned.
