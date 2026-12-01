# Multicore audio: what Oscairn learned, and what MDT can take

Research notes, 2026-12-01, read-only against `/home/jeff/bastel/github/oscairn` (HEAD 12a87300). Paths below without a prefix are into oscairn. MDT state from `port/LINUX_BUILD_PLAN.md` ("Audio threads: ..."), `port/PLUGIN_PLAN.md`, `plugins/plugin_api.h`, `third-party/Synth_J6`, `port/addon/teensyaudio/AudioStream.cpp`.

## Verdicts first

1. **Oscairn has no per-voice or voice-group rendering.** Its unit of parallelism is the plugin instance (a graph node), run in waves. Its CLAP host deliberately does not offer `clap.thread-pool`, the CLAP extension for per-voice work (`core/clap-host/README.md:64`, `:131`). There is nothing to copy for voice groups. The prior art to follow is AMYboard's DSP API v6 (tulipcc), which is built and measured: Rings at polyphony 4 split over the ESP32-S3's two cores runs at about 52 % of its serial cost (section 2c). PicoVintage's RD engine also splits its voices across the RP2350's two cores (section 2b).
2. **Oscairn did name the problem voice groups solve:** "one thread needing more than its own time: a worker's audio thread renders its plugins one after another on one core and cannot use a second" (`docs/rfcs/0046-voice-importance-across-parts.md:387-395`). Its answers work at instance level: parts get separate instances by default (RFC 0045 step 9c, built), a shared instance would split under load (step 9, designed, not built: `docs/rfcs/0045-audio-scheduling-on-small-devices.md:1716-1745`), and voices are shed by a load guard (RFC 0045 step 12, built).
3. **Their scheduler is very close to MDT's, and confirms MDT's choices:** fork-join per wave, one 64-bit CAS word holding generation + next job + count, the dispatching thread takes jobs too, and a "last one wakes the dispatcher" counter (`core/engine/src/AudioHelpers.cpp:57-91`). MDT reached the same design and hit the same ticket bug (LINUX_BUILD_PLAN "A scheduler bug the overlap exposed").
4. **Worth taking for MDT, in order:**
   - (a) A "worth it" gate: wake helpers only when the work moved off the audio thread, besides the largest job, would be at least about 30 µs (`core/engine/rust/src/run.rs:513-520`).
   - (b) The PM QoS wake-latency request (`/dev/cpu_dma_latency` = 0). On a Cortex-A53 it took worker wake-ups from 330-400 µs down to 32-64 µs.
   - (c) Turn transparent huge pages off for the process.
   - (d) Run helpers in the dispatcher's floating-point environment (FTZ).
   - (e) Never wait past the callback's deadline: fade and count the late part instead.
   - (f) Pin to a set of audio cores, never one core per thread.
   - (g) Regression tests that count work, not time.
5. **Proposal (section 4).** AMYboard v6's three-stage contract becomes an optional, additive MDT plugin API: `begin` (serial: plan and shared modulation; returns k active voice parts), `part(p)` (any thread: one voice into host-owned scratch) and `mix` (serial: sum in voice order with `done[]`, then shared FX).
   - **One code path.** `AudioPluginSlot::update()` runs the three stages serially on the Teensy and on one thread. Scratch is the slot's (RAM2 on the Teensy), so the output is identical everywhere.
   - **Voices are the parts; the host packs them into items by cost.** Determinism comes from the voice order, so the grouping is free.
   - **The port's scheduler** wakes the helpers before `begin`, claims items with today's ticket word, and lets the last finisher run the join. At a deadline the audio thread runs the join itself with the late parts silent (counted, with a leaky bucket to serial).
   - **The overlap keeps working.**
   - **Expected gain:** zero for J6 as it is today (it is not the critical path on the A7). Worthwhile for plugins that cost more than about the tail, roughly 0.7 ms per block on the A7: OB-Xf, VS, a Rings port, ROM engines, and Dexed or LXR through the same object-level interface.
   - **Recommendation:** first do items 4(a)-(e) above, which help every task. Build the scheduler hook when such a plugin exists.

## 1. What Oscairn does for multicore

### Architecture

- **Graph in waves** (RFC 0034, `docs/rfcs/0034-parallel-graph-rendering.md:34-62`). A node's wave is one past its sources' waves and past those of nodes sharing its engine. Each step is split into three parts:
  - prepare: on the audio thread, mixes the inputs and merges events into the step's own buffer;
  - render: the plugin's `process()`, on any thread;
  - finish: on the audio thread, in plan order (meters, note ends, lanes to later steps).

  It is exact because only render moves; all shared state is touched serially in serial order (`:57-62`). The code is in `core/engine/rust/src/run.rs:489-548`.
- **Plugins in worker processes** (RFC 0010; the default, for crash isolation). A worker is a process with one SCHED_FIFO audio thread. The engine hands it a block over shared memory plus a futex, and `startProcess`/`finishProcess` split `process()` so all workers of a wave run together (`0034:71-79`).
- **Audio helpers** for plugins in the engine's own process: min(3, cores-1) threads, real-time, sleeping on a futex between dispatches (`core/engine/src/AudioHelpers.cpp:30-55`).
  - Jobs are claimed with a CAS on generation<<32 | count<<16 | next (`:57-70`).
  - The dispatcher works too, then spins 4096 polls and sleeps until the last job's finisher wakes it (`:72-91`).
  - Only one graph uses the pool at a time (`busy_` try-acquire; otherwise it renders alone, `:74`).
- **Placement groups** (RFC 0045 step 13, `0045:1488-1620`). A part's chain is fused into one worker process with one round trip per wave. The `chain` policy is the default on the FANTOM-07 (4x A53).
- **Late work** (RFC 0045 steps 4 and 6, `0045:383-418`). No wait goes past the callback's deadline (start + period - 15 % reserve). A block given up is faded, its events are carried to the next block, and it is counted. Optionally each wave's deadline = callback deadline - what the later waves took in the last block (`run.rs:466-473`).
- **Admission per core** (RFC 0025, `docs/rfcs/0025-resource-budgets.md:145-150`). A Performance fits when its total ≤ budget × audio cores (cores-1) and its costliest chain ≤ budget × one block.

### Measured

- **Wave parallelism, Mac (16 cores), workers** (`0034:117-124`). N parts of synth→delay, 128 frames:

  | parts | serial | parallel |
  |---|---|---|
  | 1 | 65 µs | 64 µs |
  | 2 | 122 µs | 69 µs |
  | 4 | 223 µs | 82 µs |
  | 8 | 459 µs | 135 µs |

  These plugins are light, so this measures the hand-off.
- **Helpers, in-process plugins** (`0034:140-149`):
  - 4 parts: 193 → 91 µs;
  - "Sick tines" (16 nodes): 427-500 → 190-217 µs;
  - "Drifting": no gain (one sfizz part takes nearly the whole block; the critical path rules).
- **Spinning vs sleeping, Mac** (`0034:151-155`):
  - spinning 100 µs after each dispatch: +10 % of a core, no consistent gain;
  - spinning until the next block: >200 % of a core, and blocks became slower and erratic (mean 506-566 µs, worst >15 ms).

  Conclusion: helpers sleep.
- **The "worth" gate** (`0034:96-99`): dispatching every wave made light Performances 5-20 µs per block slower. Helpers are now woken only if the wave's total - its largest job ≥ 30 µs (`OSCAIRN_HELPERS_WORTH_US`). At idle no helper wakes, and idle CPU did not change (`0034:157-161`).
- **FANTOM-07 (4x A53, Linux 4.19 PREEMPT)**:
  - cyclictest worst 38-48 µs (`0045:83-86`);
  - a worker's wake took 330-400 µs because cores 1-3 entered deep idle (`cpu-sleep`, exit 1500 µs) about 40 times a second. Holding `/dev/cpu_dma_latency`=0 brought it to 32-64 µs (`0045:362-381`, `:1117`);
  - transparent huge pages stalled a worker 5-23 ms every 10.24 s (khugepaged). Fixed with `prctl(PR_SET_THP_DISABLE)` (`0045:349-360`);
  - a worker costs about 45 µs per block even when asleep: two scheduler wake-ups (`0045:1490-1494`);
  - plugin groups, 22-node shape at rest: 401-913 → 215-229 µs (`0045:1536-1540`). On the unit, lost blocks in a pedalled passage: 26-31 with a worker per plugin, 0-1 with `chain`, and an unstable pool of 3 (`0045:1567-1569`).
- **Engine spin with more threads than cores** (`0045:798-815`). An engine polling up to 200 µs while 9 workers shared 4 cores went from about 45 % to about 65 % of a core. A polling FIFO thread keeps peers of its priority off its core, so spinning is now allowed only while every real-time thread has a core (`spinWindow`).
- **Display interference** (`0045:87-91`, `:695-746`). Software rendering of the UI stalled the engine and two workers for 3-6 ms at once. Mitigation: audio off the IRQ and display core.

### What didn't work, or was left

- Dispatching on every wave: cost more than it saved, hence the worth gate.
- Spinning helpers: see above.
- Waiting for a block running one block late inside the callback: starved later waves; withdrawn the same day (`0045:428-446`).
- A core per worker, pinned by profile: wastes cores as load moves (`0045:1082-1087`, `:1885`).
- Live moves of plugins between threads: "no live moves", placement only at load time (`0046:409-416`).
- Dynamic dataflow (start a node when its last source finishes) was deferred; waves are simpler to keep exact (`0034:191-194`).
- One-block-delay workers: not the default (adds latency; `0010:108-110`, `0034:195-197`).
- Step 3 of RFC 0034, "measured on the target", is still unchecked (`0034:13`).

## 2. Per-voice / voice-group rendering

### 2a. In Oscairn: not done

- Inside a plugin a voice is never put on another thread. The voice-budget extension (`oscairn.voice-budget`) lets the host give each plugin a voice limit and have voices shed (`docs/plugin-porting.md:217-250`). Voices are a unit of cost and shedding, not of scheduling.
- Parts that would share one instance get their own instances by default ("parts apart", `0045:500-548`), so they become separate nodes and run in parallel. This trades memory for parallelism (4 Sampler parts: about 144 MiB shared against about 339 MiB as separate instances, `0045:1743-1745`).
- **Useful transferable ideas:**
  - **Prepare/render/finish:** shared modulation and events are computed serially in prepare, and the parallel part only reads them.
  - **Determinism:** every mix is done in a fixed order, built with `-ffp-contract=off` so that no fused multiply-add changes the result (`0045:1515-1517`). The same rule is needed for voice-group sums.
  - **Cost per voice:** fitted as (block time - rest) / voices, rest taken only from silent blocks, and a lane's cost = the median of its last 5 blocks so that single spikes are ignored (`0025:82-110`, `0045:1209-1216`).

### 2b. Prior art in our own tree: PicoVintage RD (`plugins/PicoVintageSynthCollection`)

- `instruments/PicoFaceRD/src/rd_engine/rd_new_engine.cpp:696-731` (`renderVoicesBlock`) renders voice-outer, sample-inner: the even or odd voice indices into an int32 accumulator.
- `:733-760` (`renderBlock`): core 0 publishes the block parameters, then:
  - `__dmb`, then rings the doorbell (`req++`);
  - renders the even voices;
  - spins on `done`, `__dmb`, and adds core 1's buffer.

  That is one rendezvous per 64-sample block. Core 1 polls in a RAM-resident loop (`:594-600`, `:631-644`).
- Integer sums, so the result is independent of the split. The single-core path is the same function with the parity filter off (`:736-740`).
- Its doc (`instruments/PicoFaceRD/doc/RD_PORT.md:168-172`, `:200-206`) records an asymmetric split in an earlier version: core 0 renders 1/3 of the voices plus the interpreter, FX and UI, core 1 renders 2/3. That review found "split imbalance" and "a flash-resident core1 loop" among its hot-path findings.
- Lesson: parameters are published before the doorbell, voices render into a per-core buffer, there is one join per block, and the sum is deterministic.

### 2c. Prior art that is built and measured: AMYboard DSP API v6 (tulipcc, ESP32-S3, 2 cores)

Paths are relative to `~/bastel/github/tulipcc`. It was built on 2026-11-30 (commits 2bd4eb4e and a45130ea; the plan is row 4i of `usb-expander-plan.md:830-839`).

- **API** (`tulip/amyboard/dsp/amyx_dsp.h:217-266`), optional fields:
  - `max_parts` (at most 8), `part_channels`, `part_extra_frames`.
  - `num_parts(mem, io)`: serial, once per block, after the events. Voice allocation, planning and shared modulation go into read-only block state. It returns k active parts (0 means nothing to render).
  - `process_part(mem, io, p, scratch[p])`: any core, any order, concurrent with the other parts. It reads only the raw inputs, the plan and part p's own state. It writes only part p's state and the host-owned `scratch[p]`. It never touches the chain's output.
  - `process_mix(mem, io, scratch, done[], k)`: serial. It sums the parts in index order 0..k-1, then runs the shared post-FX.
  - `process()` must equal the three stages run serially, and is written as exactly that, so there is one code path (`tulip/amyboard/dsp/mi/modal_res.cc:683-696`).
- **Late parts** (`amyx_dsp.h:241-252`). The host may stop waiting for a part: `done[p] = 0`, and the mix treats that part as silent. Because the late part may still be running during the mix, the mix must not touch any part's state. Ordering rule: nothing else (events, set_param, the next `num_parts`) runs until every part of the block has returned.
- **Board scheduler** (`tulip/amyboard/dsp/host_esp/dsp_host_rt.c:199-370`):
  - The audio task wakes the part task on the other core first, then runs `num_parts()`, so the wake latency hides the serial planning (`:279-281`).
  - A single part stays on the audio core (`:286-288`).
  - Parts are claimed one at a time from a shared word; the audio core claims too (steals).
  - A barrier with a deadline (`:301-310`), then `process_mix` with `done[]`.
  - A late part feeds a leaky bucket that turns the slot serial (`:359-369`).
  - Admission per core from per-part costs: core 1 ≤ 70 %, core 0 share + worker ≤ 90 %.
- **Measured** (commit 2bd4eb4e):
  - Split costs about 52 % of serial, with about 2k cycles of overhead per block.
  - modal_res (Rings) at polyphony 4: core 1 at p99 38-46 %, against 102 % serial on one core; 0 late parts under worker load.
  - Bit-exact host ↔ board needs `-ffp-contract=off`: GCC's FMA contraction caused errors of up to 812 LSB (`usb-expander-plan.md:729`).
- **Traps they found:**
  - Shared RNGs inside the engine: Rings needed one RNG stream per voice, so string models at polyphony 2/4 now differ from 1.0.
  - Shared scratch buffers.
  - Polyphony 1 can't split.
- **Harness checks** (`tools/amyboard-usbif/dsp-host/src/slot_host.cpp:680-775`):
  - parts serially, reversed, skipping a part, or odd parts on a second thread;
  - a guard that the parts never wrote `io->out`;
  - guard floats after each scratch channel;
  - TSan.

  CI holds split = serial = reversed = 2 threads, bit-exact.

**Oscairn and AMYboard compared.** Oscairn splits at the instance level (waves of nodes, separate instances per part, voice shedding); it never splits inside a plugin. AMYboard splits inside the plugin, at the voice level. The two share the shape that matters:
- serial prepare, parallel render, serial finish;
- shared state touched only in the serial stages;
- a fixed summing order;
- `-ffp-contract=off`;
- a deadline that turns a late job into counted silence;
- the dispatching thread works too.

AMYboard's v6 is the template for MDT. Oscairn adds the system-level lessons (section 3).

## 3. Other techniques worth taking for MDT

| Technique (Oscairn) | MDT today | Recommendation |
|---|---|---|
| Worth gate: wake helpers only if total - largest ≥ 30 µs (`run.rs:513-520`, cost = last block's time per step) | Helpers woken every block; at idle 2-3 threads cost more than 1 (S3: 0.22 → 0.25) | Gate `parallel_update()` on the tasks' last costs (`par_cost`, already sorted every 64 blocks): no wake if the phase total - largest task < W. W from measurement on the A7 (start around 60-100 µs: the measured wakes there are 10-30 µs and more out of deep idle) |
| `/dev/cpu_dma_latency` = 0 while the device runs (`0045:362-381`) | Not done; the S3 and S5 mini use cpuidle | Linux host build: open it in the audio start path and keep it open. postmarketOS has the node (root or udev); stock Android doesn't allow it (say so once and go on). Measure wake p50 before and after |
| THP off (`prctl(PR_SET_THP_DISABLE)`, `0045:349-360`) | `mlockall()` only | One `prctl` at start-up in the Linux host build. Check `/sys/kernel/mm/transparent_hugepage/enabled` on the phones |
| Helpers in the dispatcher's fenv (`AudioHelpers.cpp:65`, `:79`) | Helpers are threads started by the audio thread | Copy the audio thread's FPSCR/FPCR (FZ, DN) into each helper per dispatch, or assert it. FTZ matters for J6, DX and SM (`PLUGIN_PLAN_PICOVINTAGE.md:103`). Circle: check that core 3's FPCR matches core 1's |
| Never wait past the deadline; fade, carry events, count (`0045:383-418`, `:204-222`) | The audio thread waits for a claimed item without a bound (LINUX_BUILD_PLAN next steps, "A late helper") | As planned: a deadline at the join or barrier. Treat a missing item as silence for that block (a short fade on the next one), count it, and drop a task that keeps missing to "audio thread only" |
| Core set, not core per thread; audio off the IRQ/display core (`0045:1077-1095`, `0046:375-386`) | Plan: pin audio + helpers to CPU1-3 | Pin to the set {1,2,3} with one `sched_setaffinity` mask for all audio threads, not one CPU each; let the RT scheduler place them |
| Spin only while every RT thread has a core (`spinWindow`, `0045:807-815`) | Helpers spin 200 µs | On the phones (PipeWire + display + MDT's threads > 4 cores) spinning steals the core the tail wants. Keep the planned "spin through the period, sleep at its end", but only with threads ≤ free cores |
| Work counters as tests (`docs/developer-guide.md:181-207`, `core/engine/rust/src/work.rs`) | `.sim` tests check sound, not cost | A `tests/host` check that reads `audiothreads` / `audioprof` counters at idle: helper wakes per block = 0, objects updated at idle ≤ N, claims per block ≤ items. Fails on any machine when a change adds per-block work |
| Voice shedding before a miss (load guard, `0045:874-1060`), median of 5 blocks | Nothing | Later, through the API: a plugin's `set_voice_limit` (optional). Only after the deadline handling above |
| Admission: total ≤ budget × cores and critical path ≤ one block (`0025:145-150`) | Partition + overlap; the tail is the measured limit | The same two numbers explain MDT's measurements. Voice groups reduce the largest task; only tail work (a second parallel phase) reduces the tail |
| Memory layout: buffers in one allocation in run order (`core/engine/rust/src/audio.rs:1-5`) | Blocks from the pool; ticket word and done counter in globals | Ticket word and `par_done` on separate 64-byte lines (already planned). For voice groups: each group's voices and buffer on their own lines (no false sharing at group boundaries) |

## 4. Proposal for MDT: voice parts (after AMYboard v6), scheduled as voice groups

### 4a. Plugin API extension (MDT_PLUGIN_API 3, additive)

Take AMYboard v6's contract nearly as it is, with one change: **parts are voices, and the host packs them into work items**. The output depends only on the voice order, never on how the voices were grouped or which thread ran them. So the host can pack voices by cost freely: by the measured cost per voice, about 2× the thread count in items, each 20-50 µs on the desktop (more on the A7, see 4b). That gives AMYboard's determinism with the grouping MDT's many cheap voices need. My first draft had a fixed group count per plugin; it is dropped, because a fixed count ties the summing order to the grouping.

Append to `mdt_plugin_desc` (existing descriptors leave the new fields zero, so nothing changes for them):

```c
  // optional voice parts (all set, or max_parts = 0)
  uint8_t max_parts;        // e.g. the polyphony; 0: render() only
  uint8_t part_channels;    // scratch channels per part (J6: 1, mono before its chorus)
  uint8_t (*begin)(void *inst, uint16_t frames);
      // serial, audio thread, after the block's events: shared modulation
      // (LFO buffer), arp / voice planning, silence. Returns k active parts
      // (0: silent, nothing transmitted). May write any instance state.
  void (*part)(void *inst, uint8_t p, float *const *scratch, uint16_t frames);
      // any thread, any order, concurrently: reads only what begin wrote and
      // part p's own state; writes only part p's state and scratch[c][0..frames).
  bool (*mix)(void *inst, float *const *const *scratch, const uint8_t *done,
              uint8_t k, int16_t *l, int16_t *r, uint16_t frames);
      // serial: sums parts 0..k-1 in that order (done[p] == 0: silent, and
      // must not read or write part p's state), then shared FX, int16.
```

Rules (added to `plugin_api.h`'s list):
- **One code path, everywhere.** For a plugin with `max_parts`, MDT's `AudioPluginSlot::update()` never calls `render()`. On the Teensy, and on the ports with one thread, `update()` itself runs `begin`, `part(0..k-1)` in order, then `mix`.
  - Scratch is the slot's: `max_parts × part_channels × 128` floats, allocated at plugin select. On the Teensy it comes from RAM2/DMAMEM, not PSRAM: AMYboard put it in internal SRAM for the same reason. J6 needs 3 KB per slot.
  - So the Teensy output equals the ports' for any thread count. `render()` may be NULL for such plugins, or kept as the same serial path for tools.
- **Strict floating point:** `-ffp-contract=off` for plugin code that sums parts, at least for the mix (AMYboard measured 812 LSB of FMA drift without it).
- **Voice to part.** Part p is voice slot p, which keeps the order fixed. Voice allocation happens only in `note_on`/`note_off` or `begin` (serial). No RNG, scratch buffer or table that any two voices write may be shared: give each voice its own noise or RNG state.
- **Polyphony 1** returns k = 1, and the host renders it inline.

### 4b. Scheduler (port, `addon/teensyaudio/AudioStream.cpp`)

- **Discovery without MDT ifdefs.** The port's `AudioStream` (port header) gets virtuals with defaults: `begin_parts()` (returns k; 0 means not split), `update_part(p)` and `join_parts(done)`. `AudioPluginSlot` defines methods with the same signatures and no `override`. On the port they override; on the Teensy they are plain methods that `update()` calls serially.
  - Guard against signature drift with a port-side `static_assert` or test.
  - The same interface can later serve `AudioSynthDexed` (voices) and LXR (voices vs FX), the splits `LINUX_BUILD_PLAN.md` already names.
- **Partition.** A splittable object must be the first object of its task (a plugin slot has no inputs). Its task becomes voice items plus a join that runs the rest of the task's objects (the slot's transmit, its peak analyzers, its mono sum).
- **A block** (the order follows AMYboard's `sp_post` / `sp_finish`):
  1. Wake the helpers first (`audio_workers_wake`), then call `begin_parts()` for each split task on the audio thread, under the audio lock, so the wake latency hides the serial planning.
  2. Pack the k parts into items by the last cost per part (`par_cost` per part, refreshed every 64 blocks as now): longest first, about total / (2 × threads) per item, never one item per voice when a voice costs less than a hand-off.
  3. Publish the items with today's tasks (same ticket word, the audio thread claims too).
  4. **Join:** a per-task `left` counter. The thread that finishes the last item claims the join by CAS on a per-task join word and runs `join_parts(done = all 1)` plus the task's remaining objects. No extra barrier, and `par_done` / `parallel_wait()` stay as they are (the join is inside the last item).
- **Deadline (AMYboard's late-part rule).** If the audio thread reaches a deadline in `parallel_wait()` while items of a split task are out, it claims the join word itself and runs `join_parts(done[])` with the missing parts silent. Counted, and a leaky bucket turns the task serial.
  - The ordering rule still holds: a late part must have returned before `update_all()` releases the audio lock, because `note_on` / `set_param` run under that lock.
  - So the deadline lets the tail go on, but it moves the wait for a late part to the end of `update_all()`; it does not remove it.
- **Overlap:** unchanged. Block k+1's `begin_parts()` runs at the pre-render publish, and its items pre-render during block k's tail like any task. The join's transmits into tail objects go through the existing pending slots.
- **Worth gate:** split only when threads > 1, k > 1, and (task cost - largest part) ≥ W (Oscairn's rule per task). Otherwise `update()` runs the serial path.
  - On Circle only core 3 helps, so at most 2 items.
  - Granularity on the A7: an item should be well above the 10-30 µs hand-off (estimated), so in practice at least about 60-100 µs. J6's six voices (about 0.3 ms in all, estimated) give 2-3 items.
- **Affinity:** helper i starts claiming at offset i × items / threads (as already planned), so a voice's state tends to stay in one core's L1.

### 4c. What J6 would have to change (`third-party/Synth_J6/src/juno/juno.cpp:523-572`)

- **Loop order.** Today it is sample-outer, voice-inner: per sample, arp tick → `lfo_.process()` → sum of 6 `voice_[v].process(vp_, lfo)` → decimation, HPF, hiss, volume; chorus and limiter per chunk.
  - `begin`: run the LFO for the chunk into `lfo_buf[128]` (its state stays serial), set `silent` (`plugin_j6.cpp:156-168`), and return k = 6 (or the highest active voice + 1). `vp_` is read-only during the block because `set_param` runs with the audio held off.
  - `part(v)`: `scratch[0][i] = voice_[v].process(vp_, lfo_buf[i])` for i < frames.
  - `mix`: `sum = 0; sum += s[0][i]; ... s[5][i]` in voice order (skipping `!done[v]`), then the existing chain (`* 0.64`, `dec_`, `hpf_`, hiss, volume, chorus, DC, master, limit) and `to_int16`.
- **Bit identity with upstream J6.** Per-voice scratch summed in voice order from 0.0f is today's per-sample sum, provided `out * a` was not fused into the sum before. `-ffp-contract=off`, or compare once.
- **Arpeggiator.** `arp_.tick()` per sample can start a note mid-block (`juno.cpp:530-536`).
  - First version: `begin` returns 1 while the arp runs (inline, not split).
  - Later: `begin` runs the arp ticks for the block, allocates the voices it triggers with a start/stop sample (AMYboard's modal_res plans its strummer and voice allocation the same way, in `num_parts`), and each voice gates at its sample.
- **Voice state.** Put `alignas(64)` on `JunoVoice` (`include/juno/juno.h:95`) so two cores never write one line. Each voice has its own noise state (`juno_voice.h:230`). The shared `hiss_`, `dec_`, `hpf_` and `chorus_` are used only in `mix`. Check the DCO, filter and env headers for statics, then run TSan with reversed order.

### 4d. Expected gain on 4x A7

- **Arithmetic.** A split task costs begin + mix + max(item sums per thread) + about 2 hand-offs: C' ≈ (1-f)·C + f·C/n + 2h, for voice share f, n threads, and hand-off h ≈ 10-30 µs.
  - AMYboard measured split ≈ 52 % of serial on 2 cores with 4 Rings voices, close to this formula with f ≈ 0.95.
- **J6 (6 voices).** 31-33 µs per block on the desktop (`PLUGIN_PLAN_PICOVINTAGE.md:119`), so about 0.3 ms on the A7 with LINUX_BUILD_PLAN's 9.4× scale (estimate). On 3 threads: about 0.13 ms.
  - At the block level this is no gain on today's mix. With the overlap the critical path is the tail (0.67 ms of 2.9 ms on the S3), and J6 is below it and runs in parallel with other tasks anyway.
- **Heavy plugins.** Estimated Teensy load (`PLUGIN_PLAN_PICOVINTAGE.md:111`): OB-Xf 35-45 %, VS and DX 25-35 %; 16-voice ROM engines more. RD needs a whole 480 MHz core and splits its voices on the RP2350 itself. A Rings port (as on AMYboard) belongs here too.
  - A single slot of about 1.2-2 ms on the A7 is the critical path. Split over 3 threads: about 0.55-0.85 ms, roughly 2.2× on that task, and the block falls back to the tail bound.
  - On the S5 mini numbers (3 threads + overlap, K=15 0.39-0.42 B/Q) that is the difference between an xrun and headroom.
- **Pi (Circle):** 2 items at most (core 3 only) until core 2 helps.
- **Teensy:** no gain and the same output; costs the scratch (3 KB per J6 slot in RAM2) and the code.

### 4e. Tests (from AMYboard's harness, adapted)

- A control command `plugin split S off|on|reverse|skip P|threads N`, with a `.sim` that renders a J6 chord serial, split, reversed and with 2 or 3 threads. The `--null-manual` recordings must be identical, as in the overlap's bit-identity check.
- A guard that `part()` writes only its scratch: guard floats after each scratch channel, and a checksum of the slot's other outputs before and after the parts.
- A TSan run with parts in reverse order on several threads. This is how AMYboard caught shared RNGs and scratch.

### 4f. Risks

- **Hand-off cost against item size on the A7.** Hence the per-task worth gate, and measuring W before choosing it.
- **Deep idle and wake latency.** Without the PM QoS request (3(b)) a helper woken mid-block may cost hundreds of µs (Oscairn measured 330-400 µs on an A53). Waking before `begin` hides only part of that.
- **A late helper.** The deadline join keeps the tail going, but the audio lock waits for the late part (the ordering rule).
- **Determinism traps:** FMA contraction; voice state written outside the voice (shared RNGs, scratch, an allocator touching voices in `part`); k or the summing order depending on threads. All of these are forbidden by the rules and caught by the tests in 4e.
- **Scheduler complexity:** a task with parts, a join word, partition changes and the pre-render (`pre_stamp`). Covered by the tests in 4e plus TSan.
- **Upstream API churn.** Fields only the ports profit from. Keep them out of the API until a plugin that needs them is in, and do 3(a)-(e) first.
- **Zero-API alternative, worse:** two slots of the same plugin on one MIDI channel with notes split between them gives slot-level parallelism today. It doubles the shared FX and the parameter handling; this is Oscairn's "parts apart".

## 5. What I couldn't verify

- No Oscairn measurement is on a Cortex-A7. Theirs are an M-series Mac, an arm64 container, and the FANTOM-07's A53. RFC 0034's own target measurement (step 3) is open.
- Oscairn's in-process helpers are rarely used on the device, where plugins run in workers. The helper numbers are from the Mac.
- The A7 cost of J6 (about 0.3 ms) and of the heavy PicoVintage engines are scaled estimates, not measurements. So is the A7 hand-off cost (10-30 µs).
- Whether MDT's host helpers inherit the audio thread's FTZ/DN bits, and whether core 3 under Circle has the same FPCR as core 1.
- Whether J6 gives bit-identical output with per-voice buffers (depends on the compiler's FMA contraction in the current loop). I did not build or run anything.
- That `JunoVoice::process()` writes nothing shared beyond its own members: read for `juno_voice.h:155-235` and the DCO header only, not exhaustively (DCO, filter and env internals).
- AMYboard v6: read the header, the board scheduler, the harness, modal_res's `process()` and the commit messages. I did not run their tests. Their numbers (52 % of serial, p99 38-46 % against 102 %) come from commit 2bd4eb4e's message. Their open issue: a host/board mismatch at polyphony 4 in the worker context (a45130ea: "Worker: FM Voice and String+Reverb still differ"); inline is bit-exact.
- Whether a deadline join in MDT is worth its complexity, given that the late part must still be awaited before the audio lock is released (4b).
- `/dev/cpu_dma_latency` access on the postmarketOS S3/S5 images (permissions) was not checked.

## Review by tulipcc (AMYboard), 2026-12-01

The tulipcc session read section 4 and agrees with the adaptation (the voice-order sum with cost-based packing is better than a fixed group count). Its corrections and additions:

- **Late parts:** on AMYboard a late part keeps rendering into its own scratch, `process_mix` treats it as silent (`done[p] = 0`) without touching its state, the scratch is discarded; the voice is consistent, one block "ahead" of what was heard; the next block's planning waits for it (a hard miss for the leaky bucket). **For MDT: drop the silence policy.** AMYboard is hard real-time per 32-frame block; MDT renders 7.5 blocks per 960-frame period into a buffer, so a part late within one block is absorbed by the period's slack, and silence would trade a probable non-event for a certain dropout. The join always waits for all parts; lateness is counted for diagnostics; a guard, if any, per period (a period projected past its deadline turns the slot serial for the next periods). This also removes the deadline-join complexity and keeps the output identical whatever the timing.
- **Strict floating point is not needed for 1-vs-N identity:** the same compiled code runs on every thread and the mix sums in a fixed order, so any FP mode gives identical output within one binary. AMYboard's 812 LSB were cross-architecture drift (x86 host vs Xtensa board). Strict FP only for Teensy == port (or == upstream engine) parity. Relaxed FP (contraction, even `-ffast-math -fno-finite-math-only`) measured inaudible on the board (<= 0.05 dB band difference) and 8-20 % faster; the board uses per-plugin contract / fast by default and strict for parity tests.
- **Flush-to-zero / default-NaN is a determinism issue:** a helper with other FPSCR / FPCR flush bits than the audio thread renders denormal-range voices differently, breaking 1-vs-N identity only on quiet tails. Set the bits explicitly in every helper at start (Circle: per core), and add a decaying-tail case to the threads `.sim`. (This applies to today's task scheduler already, not only to per-voice parts.)
- **The prepare / mix boundary:** begin = everything stateful and shared plus every per-sample value voices read (LFO buffer, arpeggiator ticks as voice start / stop samples, glide targets, global pitch bend per sample); part = everything per voice including per-voice nonlinear stages (filter, VCA, voice noise); mix = everything on the sum (HPF, chorus, hiss, DC blocker, limiter, master). Watch per-voice code reading shared state lazily (a voice reading parameters `set_param` changes: safe in MDT, `set_param` runs with the audio held off) and static caches in DSP helpers (a wavetable's "last index" static, `static` locals in oscillator code): the reversed-order TSan run catches them.
- **The last-finisher join is fine for MDT** (the joined objects transmit into pending slots); AMYboard mixes on the audio thread only because it writes the inline chain. Keep the per-part cost measurement off the critical path (every 64 blocks); k and voice -> part fixed per block.
- **Wake before begin + the 30 us gate + `/dev/cpu_dma_latency` = 0** is the right combination; the deep-idle wake (330-400 us) dwarfs the scheduler's details, so the PM QoS request matters most. Check postmarketOS's permissions for it early.
- **Agreed:** add the API with the first heavy plugin; a Rings port is a good first one (AMYboard's `tulip/amyboard/dsp/mi/modal_res.cc` split is the template).
