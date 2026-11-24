# MDT onto upstream 2.0.13 (unified sequencer): staged replay

Status 2026-11-24: plan. Our MDT work is `rebase-upstream` (76 commits on
upstream 2.0.5, 3c921db8; same content as `circle-port`, which is on 2.0.1).
Upstream `main` is now 259129e3 ("preview 2.0.13"), 27 commits further.

## What changed upstream (2.0.5 to 2.0.13)

- **Unified sequencer** (`sequencer/unified_seq_*`, about 18k lines): it replaces
  the classic sequencer (`sequencer.cpp`, `seq.song/chain/note_data`), the
  LiveSequencer, the tracker (`ui_mdtracker`), the arranger, the grid song
  editor and the drum / melodic pattern editors. All of these files are
  deleted.
  - Model: 24 tracks (12 song + 12 live, 4 layers each); patterns of 1..128
    steps with notes (`UseqNote`: step, tick, note, vel, len, layer, kind) and
    FX; chains of 16 slots; song rows with cells per track; song parts; a song
    grid; tape tracks; per-track instrument (`UseqInstrument`, codes 0..15,
    16..64 MIDI/CV, 65/66 TRIO2/ANALOG2).
  - Engine (`unified_seq_engine.h`, global `useqEngine`): start(row) /
    startPattern / stop, requestMute(track, mute, when), requestPart,
    inputNote, setBpm, row / step / trackPos, ... No solo.
  - UI: one page, `UI_func_unified_sequencer`, tabs SONG, CHAIN, PATT, LIVE,
    TRACK, MORE (`useq_open_page(tab)`).
  - Pages that no longer exist (our controllers and tests use them):
    `UI_func_song`, `UI_func_mdtracker_pattern_editor`, `UI_func_livesequencer`,
    `UI_func_seq_mute_matrix`, `UI_func_drum_pattern_editor`,
    `UI_func_melodic_pattern_editor`, `UI_func_arpeggio`, `UI_func_synth_kits`.
  - The engine's config has three cases: `__IMXRT1062__` (Teensy), `__linux__`
    / `USEQ_HOST_TEST` (upstream's own Linux build), else. Our Circle build is
    neither Teensy nor Linux: check what it gets (note budget, FLASHMEM,
    platform block in `unified_seq_config.h`).
- **Synth Drums** (Ivaylo Milanov, from LOOM-8, `synth_drums/`): instrument
  `USEQ_INS_SYNTHDRUMS` (15), its own page `UI_func_synth_drums`, kits, the
  drum table, a second delay send. Our LXR engine used the same names
  ("Synth Drums", `UI_func_synth_drums`, `MDT_INST_SYNTHDRUMS`, `synthdrums_*`).
- **Files moved** into `display/`, `analog/`, `ambient/`, `effect/`, `mam/`,
  `midi_player/` (62 renames): the port's source lists (`port/app/mdt/*.mk`)
  must follow.
- 200+ MIDI CC (`midi_cc_mapping.h`, `midi_cc_params.h`, `midi_routing.h`),
  mixer and `midi_devices.cpp` changes (our USB host MIDI, My Kontrol and
  Jam hooks are in that file).
- Upstream fixed 3 of our 7 `upstream-fixes`: the menu count (65 / 60 now
  correct), Braids `buffer[128]`, the APC song grid (no `handleNoteOn`).
  Still needed: the `snprintf` size in `check_internal_sd_card()`. Obsolete
  (files deleted): the song loop cases, the tracker's `msp[]` bound. Check
  the "portable code" commit against what is left.
- Upstream has 54 `MDT_CIRCLE` uses of its own (its Linux / PortMaster /
  Steam Deck build). Keep them unless they break our Circle or desktop
  build; list any changed behaviour in the stage report.

## Approach

Not one `git rebase`: a replay in stages onto a new branch `useq` from
`upstream/main`, by cherry-picking our commits in groups. Each commit gets
one of:
- **pick**: applies, or with path / conflict fixes only;
- **adapt**: same purpose, small changes to the new API (still one commit,
  message says what changed);
- **drop**: upstream has it, or it only fixed deleted code;
- **reimplement**: built on the removed sequencer; not replayed. It goes on
  the reimplementation list (end of this file) with what it did, for a
  separate design step.

Order inside a stage: as in `rebase-upstream`. Keep our commit messages
and the split by kind (bug fix / port hook / feature). Don't squash.

## Working setup (stage 0)

1. `git -C MicroDexed-touch branch useq upstream/main`
2. `port/tools/worktree.sh add useq` -> `.claude/worktrees/useq` (parent on
   branch `useq` from master, MDT on the existing branch `useq`, other
   submodules at the recorded commits).
3. All work in that worktree. The main checkout (`circle-port`, master) is
   not touched; other sessions use it.
4. Builds: the worktree's own `port/host/build`; Circle with
   `make -C port/app/mdt BUILD=<worktree>/build/circle-useq` (never the main
   checkout's objects or kernel image). Tests: `MDT_TEST_PORT=5120
   port/tests/host/run.sh`.
5. Release `.hex` files that upstream stored as plain blobs show as modified
   under LFS: `git update-index --skip-worktree` them or delete them, never
   commit them.
6. `git -C MicroDexed-touch config rerere.enabled true` (already set).
7. Teensy builds (`port/tools/teensy-build.sh`, from the worktree) are allowed
   for this replay whenever they help catch breakage the port builds don't
   compile (Teensy-only `#ifdef` branches, moved includes). No pushes.

## Stages

Each stage ends with: desktop build, the tests that apply, Circle build,
commits in both repos (MDT first, then the parent with the submodule
pointer), and a report appended to this file under "Stage reports": what was
picked / adapted / dropped / flagged, open problems, test results. Stop at
the end of each stage and wait for review. Stop early on anything that needs
a decision (see "Decisions").

### Stage 1: upstream 2.0.13 runs on the port

Goal: plain upstream plus our platform commits builds and boots on the
desktop (headless, tests) and the Pi (Circle build; deploy only when asked).

| commit | action |
|---|---|
| 3b39c358 Synth_Dexed: Teensy audio wrapper on Circle | pick |
| 53e6d9ac Synth_Dexed: SYNTH_DEXED_NO_NEON | pick |
| 90757ddb Circle port builds and runs headless | pick (files moved: ambient/, effect/); its Braids part is now upstream |
| d5459570 AudioExtMem8 64-bit addresses | pick |
| bdc65d9d USB host MIDI: usb_midi_current | pick (midi_devices.cpp changed upstream) |
| 20541c5c Builds with clang | pick, drop the parts upstream has |
| ffd25bf3 check_internal_sd_card() snprintf | pick (still needed) |
| 6a65d23f ui_screensaver_running() | pick or drop (upstream may have it unconditional) |
| 4fee8c94, 97debb11 board shortcut buttons / hook | pick |
| 45b0bd95 menu jumps by id for test automation | pick |
| 8478ac31 _LCDML_DISP_cnt | drop (upstream fixed it) |
| 09021b4f Load performance: PREVIEW toggle | pick (UI only) |
| 2094cfac Portable code for all builds (upstream-fixes) | adapt to what is left, or drop |

Port side (parent repo, branch `useq`): `port/app/mdt/mdt-sources.mk` and
the other `*.mk` for the new files and directories (sequencer/,
synth_drums/, display/, analog/, ...); include paths; whatever the
unified sequencer needs from the platform (PSRAM / EXTMEM for its note
budget, see the config note above). `tests/host/navigation.sim`: fix page
names that changed. `drums.sim`: keep if it still applies.

Also check: `port/host/core/hostcontrol.cpp` `go NAME` (dlsym of UI
functions) still works; the page names in `port/tools/*.py`.

### Stage 2: controller infrastructure and My Kontrol

| commit | action |
|---|---|
| 97564884, 25961261 controller hooks (follow target, transport, tempo, record, pattern editor) in circle_ni.cpp | adapt: transport / tempo / record to `useqEngine`; pattern editor hook to `useq_open_page(2)`; anything without an equivalent: flag |
| 0d497aa1, 6d51f504, 3f5319e2, 01bc0b3f, c3f7d1ef voice / preset steps, instrument page, default target | pick (instrument code); check instrument numbering against `UseqInstrument` |
| 221d5baf My Kontrol + virtual input | pick; page jumps to removed pages -> unified sequencer tabs |
| 99338b81 virtual_input_shortcut() | adapt: shortcut 3 (pattern editor) and 4 (song) -> `useq_open_page(2)` / `useq_open_page(0)` |
| 6b975636 virtual_input_push() long pushes | pick |
| 7c939765 My Kontrol: MDT 2.0's pattern editors | adapt to the PATT tab, or flag |

Tests: `mykontrol.sim` updated for the new pages.

### Stage 3: the Maschine Jam (own driver, reduced control) and My Kontrol

Changed by the user (2026-11-24): the Jam is no longer an APC.

Jam / APC:
- **Dropped** (not replayed): 62a26b45, 2310453a (Jam as APC via
  circle_ni.cpp), be3430b6 (Jam as MDT's APC, MASCHINE_JAM needs APC=2),
  27a1db97 (the Jam's own controls on top of the APC emulation), 96a2a2f0,
  6b2357f0, a116c609 (APC song mode tweaks; upstream reworked apc.cpp for
  the unified sequencer). Upstream's APC support stays as upstream has it.
- **Driver**: `maschine_jam.cpp/.h` and `jam_control.h` from the tip of
  `rebase-upstream` (= circle-port) as ONE squashed commit, with the APC
  bridge removed (`jam_apc*`, the APC layer, `maschine_jam_led()`,
  `MIDI_BY_APC`, the APC=2 path), plus its hook in upstream's
  `midi_devices.cpp` (`maschine_jam_loop()` next to `mykontrol_loop()`). If
  removing the bridge turns out to be a large change: stop and report.
- **Reduced control**: `jam_control.cpp` as ONE squashed commit, keeping
  what does not need the removed sequencer, adapted where the unified
  sequencer has a direct mapping: attach, LEDs, transport (PLAY, Shift +
  PLAY, REC = record arm, TEMPO + encoder, Shift + TEMPO tap), the Pad view
  (drum 4 x 4 / chromatic keyboard of the selected track's instrument,
  notes through the unified sequencer's input), group buttons selecting the
  unified sequencer's track, the mode buttons opening its tabs (SONG ->
  SONG, Shift + SONG -> LIVE, STEP -> PATT), BROWSE as a modifier for sound
  pages, mute / solo where the engine has it (`requestMute()`; solo:
  flag). The LXR Synth view stays out until LXR is built (stage 4). The
  rest (Arrange, Scene, Step, Live, Live song views, seq_ops, STEP as a
  modifier, ...) goes to the reimplementation list with what each did
  (stage 5).
- Port side: MASCHINE_JAM in the `.mk` lists again, the stage 1 / 2 Jam
  `__has_include` guards gone, the Jam HID bridges (`mdtjam.cpp`, the
  desktop's hidraw / vhid) kept working. Tests: a reduced `jam_basic.sim`
  for what exists now (must pass); the old `jam.sim` moves to
  `tests/host/disabled/` as the reference for stage 5.

My Kontrol ("get most of it in; it will be revisited later"):
- REC arms / disarms recording in the unified sequencer (as the page's REC)
  instead of opening the TRACK tab.
- Shift + M opens the LIVE tab in its mute matrix (MTX) mode: a small MDT
  hook in the unified sequencer's UI (open LIVE in a given mode), its own
  port-hook commit.
- Keyboard follow on the sequencer page for the instruments not followed
  yet (multisample, slices, granular, analog / trio, Synth Drums), with
  preset steps where the instrument has presets; MIDI outputs stay
  unfollowed.
- Teensy RAM1: get back the 32 KB that MY_KONTROL cost on psram-capacitive
  (FLASHMEM for My Kontrol / virtual input code that is not time-critical),
  checked with the Teensy build's memory report.
- `mykontrol.sim` updated, must pass.

Tests: board, navigation, mykontrol and the new Jam test pass; drums.sim
is expected to fail until stage 4. Builds: desktop, Circle, Teensy (default
and `-f "-D MY_KONTROL -D MASCHINE_JAM"`).

### Stage 4: LXR drums next to upstream's Synth Drums

Needs decisions D1..D3 first.

| commits | action |
|---|---|
| Synth_LXR third-party imports and engine (41890418, dcf1d78e, 29d1a796, 4c8eedf7, ac2695ba, c994c556, 9450fe97, 2460b46e, e4fd3867, b698e626, 7277c8d9, 6227299c, 656bd604, a2c97476; all in third-party/Synth_LXR) | pick (should apply as is) |
| MDT integration: a7ccce1c audio graph, d5832e9e drum table, bd040453 kits / perf / CC, 64ccbd93 page, d86f8a76 engines per slot, 79dac2c2 LFO sync, 3ded4e90 DJ filter, d06ef826 kit morph, 52388584 sends, 7cbcae93 FX bus page, e1c70007 kit banks, 61f623de mixer LO/HI, 65c1f7b4 JSON buffer | adapt with the renames from D1; the drum table and mixer against upstream's new ones |
| fc495842 instrument 10 (chromatic voice) | adapt: a `UseqInstrument` code (D2) and the unified sequencer's output (`unified_seq_output.cpp`, `useq_ins_list`) |
| 6bc8b265 synth drums on the Jam and the APC | APC part: adapt; Jam part: reimplement |

`port/` side: `drums.sim`, the LXR tests, `LXR_DRUMS_PLAN.md` status.

### Stage 5: reimplementation (not a replay)

The flagged items below need a design pass with the user first (mostly the
native Jam control on the unified sequencer). Not for the replay subagent.

## Decisions (for the user, before stage 4 at the latest)

Decided 2026-11-24:
- **D1:** rename ours to "LXR Drums" everywhere as proposed. No backward
  compatibility for old performances: the demo performances get
  regenerated (`tools/lxr2mdt.py`).
- **D2:** whatever instrument code fits upstream's scheme best; no backward
  compatibility needed. Default: the next free code after TRIO2 / ANALOG2
  (67), unless stage 4 finds a better fit.
- **D3:** follow upstream's pattern: stage 4 first documents how their Synth
  Drums are integrated (instrument code, drum table, sequencer output,
  mixer, page, kits, MIDI CC, performance JSON) and integrates LXR the same
  way.
- **D4:** plugin slots later, not part of this replay.

Original questions:

- **D1 LXR names:** upstream took "Synth Drums" / `UI_func_synth_drums` /
  `synthdrums_*`. Proposal: ours becomes "LXR Drums" everywhere (menu,
  page `UI_func_lxr_drums`, `lxrdrums_*`, kit files and JSON keys `lxr_*`),
  flag `LXR_DRUMS` stays. Old performances with our "synthdrums" keys: load
  them under the old keys too, or not?
- **D2 LXR instrument code:** `UseqInstrument` codes 0..15 are internal
  instruments, 16..64 MIDI / CV, 65 / 66 TRIO2 / ANALOG2. Proposal: 67
  (`USEQ_INS_LXRDRUMS`), appended like 65 / 66 so saved songs keep their
  numbers.
- **D3 drum table:** LOOM drums put their voices (sample model, 909
  cymbals) in the drum table too. Keep both engines' voices in the table,
  or LXR only through its instrument code?
- **D4 plugin slots** (branch `plugin-slots`, synth plugins as classic
  instrument 11): replay after stage 4 onto `useq` as another
  `UseqInstrument` code, or later?

## Reimplementation list

Built on the removed classic sequencer / LiveSequencer / their pages:
- **Native Maschine Jam control** (`jam_control.cpp`; 7a9404e4, bcc768e2,
  1a1aa6dc, 2040197a, 2a5368be, 27e2709a, 2de78424, 3e3a4c29): Arrange,
  Scene, Step, Pad, Live, Live song views, BROWSE / STEP modifiers, the Jam
  leading the screen. Redesign on the unified sequencer (24 tracks, chains,
  song rows and parts, live tracks with layers, the grid, tape). Plan:
  `MASCHINE_JAM_WORKFLOW_PLAN.md`, needs a new mapping section.
- **seq_ops.cpp** (3b5fdc74): pattern / chain / song operations and undo for
  editors and controllers. Check what `unified_seq_tools` offers first.
- **Solo** (98497c7b): `seq.solo_track`, the mute matrix's SOLO mode.
- **seq_track_output()** (ed80c3d1): probably `useq_track_dest()` now; drop
  if so.
- **song_arranger_request_part()** (eeaf1be5): `useqEngine.requestPart()`
  exists; drop if the keyboard song zone uses it already.
- **LiveSequencer::notifyControllerChanged() / setSongMode()** (51c70992,
  4ed0d83f), the live pattern editors' layer parameter (ff025719): hooks of
  the removed live sequencer; equivalents in the unified sequencer's UI
  as needed by the new Jam control.
- **Song loop cases** (53c192f6), **msp[] bound** (upstream-fixes d293b848):
  the code is gone; check the unified sequencer's loop and instrument
  output for the same bugs.
- Jam parts of 6bc8b265 (synth drums on the Jam).
- Tests: `jam.sim` (mostly the native control) is disabled until then;
  the APC parts that still apply move to a new `jam_apc.sim`.

- **My Kontrol on the unified sequencer** (stage 2, flagged):
  - Shift + M (was the mute matrix page) opens the LIVE tab; its MTX mode
    (the mute matrix) cannot be chosen from outside the page: needs a hook
    in `unified_seq_ui_live.cpp` (e.g. a sub-mode for `useq_open_page()`).
  - REC (was the arpeggio page, gone) opens the TRACK tab, where a track's
    arpeggiator is set. Alternative: REC arms recording
    (`useqRecorder`) - a UX decision.
  - The sequencer page follows the selected track's instrument only for
    DRUM, DX1..4, MS1 / MS2, BRAIDS, EPIANO (the five kinds the mapping
    had); MSP, slices, granular, analog / trio, Synth Drums and MIDI
    outputs are not followed (the keyboard keeps the last target) and have
    no preset steps.
  - Tests see only the page (`mdtpage`), not the unified sequencer's tab:
    a test aid for the tab would make navigation.sim check it.

## Stage reports

### Stage 1 (2026-11-24)

MDT `useq` = upstream/main 259129e3 + 11 commits (739e725f..b89f90c1);
parent `useq` 7938616 (port, submodule pointer) + this report. Worktree
`.claude/worktrees/useq`.

| commit | result |
|---|---|
| 3b39c358 Synth_Dexed Teensy audio wrapper | dropped: empty, upstream has it (TEENSY_AUDIO_CIRCLE) |
| 53e6d9ac SYNTH_DEXED_NO_NEON | dropped: empty, upstream has it |
| 90757ddb builds and runs headless | adapted -> 739e725f: upstream has most of it behind MDT_CIRCLE / TEENSY_AUDIO_CIRCLE, Braids parts too; left: granular, system_tests, extmem8 `memory_begin` unconditional, the commented-out PRIMASK code in `ambient/ambient_garden_impl.h` |
| 4fee8c94 board shortcut buttons | adapted -> 265f8307: S3 / S4 = `useq_open_page(2)` / `useq_open_page(0)` (PATT / SONG tabs) |
| 97debb11 hook outside RA_DISPLAY | picked (conflict fix) -> 0bea5e44 |
| 45b0bd95 menu jumps by id | picked -> 767415ba |
| d5459570 AudioExtMem8 64-bit | picked, upstream's TEENSYDUINO / TEENSY_AUDIO_CIRCLE branches replaced by ours -> b540bca6 |
| bdc65d9d usb_midi_current | picked -> a63a92c7 (usb_midi_current is upstream already, the commit adds AfterTouchPoly on midi_usb_2/3) |
| 20541c5c clang | picked -> 7a8bf9bd (upstream's MDT_CIRCLE branches made unconditional) |
| ffd25bf3 snprintf size | picked (conflict fix) -> fc60b461 |
| 6a65d23f ui_screensaver_running() | picked -> 98014dc4 (upstream had it only for MDT_CIRCLE) |
| 8478ac31 _LCDML_DISP_cnt | dropped: upstream's count is right (65 / 60, the last id) |
| 09021b4f PREVIEW toggle | picked (conflict: upstream's `perf_load_options` 0x7FF kept) -> 772cdbaf |
| 2094cfac portable code (upstream-fixes) | dropped: everything in it is in 739e725f, 7a8bf9bd, 98014dc4 |
| new: b89f90c1 | port hook: `unified_seq_config.h` / `unified_seq_store.cpp` use a port's `useq_platform.h` when found (`__has_include`), before the Linux fallback; Teensy, ESP32 and upstream's Linux build unchanged |

Port side (7938616):
- `mdt-sources.mk`: upstream's file list and subdirectories (VPATH), the
  unified sequencer, Synth Drums (LOOM); removed: classic sequencer,
  tracker, live sequencer, arranger, pattern editors, and (until their
  stages) mykontrol*, virtual_input, maschine_jam, jam_control, seq_ops,
  synthdrums, Synth_LXR. Defines: `MY_KONTROL`, `MASCHINE_JAM`, `LXR_DRUMS`
  off, `APC=2` kept. `-I MicroDexed-touch/display`: upstream's `touch.h`,
  `sequencer.h` and the sketch include `XPT2046_Touchscreen.h` without its
  new directory (the Teensy finds Teensyduino's library of that name).
- LXR include rules gone (`Makefile`, `HostCore.cmake`).
- `addon/arduino/include/useq_platform.h`: UseqLock = `__disable_irq()`
  (the cross-core audio lock; timer callbacks hold it, so the tick is kept
  out as on the Teensy; nests like PRIMASK), `extmem_malloc`, `yield()`.
  Used by Circle and the desktop (otherwise the desktop would take the
  `std::recursive_mutex` branch next to the audio lock: two locks, a
  deadlock risk; Circle's `std::recursive_mutex` does not compile).
- Port code using MDT's virtual input, My Kontrol and Jam checks for the
  headers (`__has_include`, `mdtinput.cpp`, `hostapp.cpp`,
  `hostcontrol.cpp`, `hosthid.cpp`, `kernel.cpp`, `mdtjam.cpp`): without
  virtual input, S1..S4 and `goto` use MDT's `circle_take_shortcut()` hook
  again (`CMDTInput::TakeShortcut()` / `PostShortcut()`), `go NAME` posts a
  jump by the page's menu id, Android's turn / push events are ignored;
  without the Jam the HID transport stays unused. These guards switch
  back by themselves in stages 2 / 3.
- `tests/host/run.sh` takes `MDT_TEST_PORT` (it was documented, not
  implemented); new `board.sim` (S1..S4, encoders, `go`, no controller);
  navigation.sim's S1..S4 part moved there.
- `port/tools/*.py`: no page names of removed pages. `go NAME` checked
  with UI_func_mixer, UI_func_unified_sequencer.

Builds: desktop (`port/host/build`, GCC) OK; Circle OK (`kernel8-rpi4.img`
3035096 bytes, `BUILD=<worktree>/build/circle-useq`; addons in
`build/circle-useq-{arduino,teensyaudio,synthdexed}`). The worktree's
circle-stdlib is not configured, so the Circle builds use the main
checkout's built circle-stdlib read-only (`STDLIBHOME=/home/jeff/bastel/cynthian/circle-stdlib`,
same commits). Not deployed, no Teensy build.

Tests (`MDT_TEST_PORT=5120`, desktop headless):
- board.sim: PASS.
- navigation.sim: FAIL as expected (My Kontrol, stage 2):
  `FAILED: expect mdtpage menu` (the first `button undo`). Its page button
  expectations (UI_func_mdtracker_pattern_editor, UI_func_song,
  UI_func_livesequencer, UI_func_arpeggio, UI_func_seq_mute_matrix) are
  stage 2's mapping and still name the old pages.
- mykontrol.sim: FAIL as expected: `FAILED: expect page DX1 MIDI channel 6`.
- jam.sim: FAIL as expected: `FAILED: expect jam view scene`.
- drums.sim: FAIL, does not apply in stage 1 (the Jam's native Step view
  and LXR drums, stages 4 / 5): `FAILED: expect control drums bd 0`.
- Smoke test by hand: the unified sequencer page opens (S3, S4, `go`),
  long push left starts / stops playback, no hang, no underruns.

Upstream MDT_CIRCLE behaviour in our builds:
- new: `config.h` GREY1..GREY4 brightened for MDT_CIRCLE ("RG353V panel
  has steeper gamma"): dividers, outlines and shadow text are lighter on
  the Zynthian display and the desktop too.
- as in 2.0.5: mixer state and splash buffer not DMAMEM, the SD content
  hint, `ui_dpad_edit_mode()` (for upstream's host window; ours doesn't
  call it), XIAO / Bluetooth parts off, `JSON_BUFFER_SIZE` 48000 on 64 bit.
- unified sequencer: no `__IMXRT1062__` / `__linux__` case for Circle ->
  `useq_platform.h` (above); `USEQ_FLASHMEM` empty; note budget 256K notes
  (2 MB) on Circle, 1M (8 MB) on the desktop (`__linux__`).

Open problems / for review:
- The GREY change: keep it on the Zynthian display, or ask upstream to
  tie it to their RG353V build?
- `XPT2046_Touchscreen.h` include: an unconditional MDT fix
  (`display/XPT2046_Touchscreen.h` in touch.h, sequencer.h, the sketch)
  would be cleaner than `-I display`, but needs a Teensy build check.
- The port's fallbacks without virtual input become dead code once stage 2
  (99338b81) removes the `circle_take_shortcut()` hook; remove them then.
- Desktop boots into UI_func_midi_channels before the first input (seen in
  the smoke test; not checked whether this is upstream's start page).
- Not run on the Pi.

### Stage 2 (2026-11-24)

MDT `useq`: 87782c66 (include fix) and 735f4529..a796e424 (12 commits) on
b89f90c1; parent `useq`: 95411a3 (include path), 16b6d14 (port, submodule
pointer) + this report.

Carried over from stage 1:
- 87782c66 (bug fix): `display/XPT2046_Touchscreen.h` in touch.h,
  sequencer.h and the sketch (the Teensy found Teensyduino's library of
  that name instead of MDT's copy). 95411a3: the port's `-I display` gone.
  Checked: desktop, Circle, Teensy psram-capacitive, progmem_capacitive and
  progmem-resistive_touch (GENERIC_DISPLAY, the XPT2046 build).

| commit | result |
|---|---|
| 97564884 controller hooks | adapted -> 735f4529: the pattern editor pages are the unified sequencer's page, which follows the selected track's instrument (`useq_track_dest(useqStore.track(useqSel.track))`: DRUM, DX1..4, MS1/2, BRAIDS, EPIANO); transport `seq_any_running()` + `handleStart()` / `handleStop()` (upstream's, they drive the unified sequencer or the Ambient Garden); page ids: no arpeggio page, live sequencer / mute matrix = the sequencer's page |
| 25961261 tempo, record, pattern editor | adapted -> 4703ba4a: tempo `seq_current_bpm()` (`useqEngine` via `useq_get_bpm()`, or the garden's), recording `useqRecorder.armed()`, pattern editor = the sequencer's page |
| 0d497aa1, 6d51f504 | picked (with the adapted context) -> 58169cd7, b245718f |
| 3f5319e2 instrument page | picked -> 42392952, plus `#include "MIDI.h"` (MIDI_CHANNEL_OMNI came through livesequencer.h) |
| 01bc0b3f, c3f7d1ef | picked -> 282fe44c, 60bb1fc8 |
| 221d5baf My Kontrol + virtual input | adapted -> 9d6074e8: as above in mykontrol.cpp; circle_ni.cpp deleted (only the Jam bridge was left in it, stage 3 brings it back); new `virtual_input_jump_sequencer(tab)` (`useq_open_page()` from the menu control); page buttons LOOP -> PATT, QUANTIZE -> SONG, IDEAS -> LIVE, METRO -> mixer, REC -> TRACK (flagged), Shift + M -> LIVE (flagged) |
| 99338b81 virtual_input_shortcut() | adapted -> aecc5c09: S3 / S4 -> PATT / SONG (`virtual_input_jump_sequencer(2 / 0)`); the UI.cpp hook (stage 1's 265f8307) and its `unified_sequencer.h` include are gone |
| 6b975636 long pushes | picked -> d761f08a |
| 7c939765 2.0's pattern editors | adapted -> 951cd57b: only `is_page()` never matching id 0xff is left (the editors are gone; ui_screensaver_running() has the check already) |
| new: a796e424 (bug fix) | My Kontrol preset steps go to the Dexed / microsynth instance the keyboard follows (`target_instance`), not the one selected on its page: with the sequencer page following DX2..4 / MS2 (and the DX1 default) they stepped another instance than shown |

The intermediate circle_ni.cpp commits (735f4529..60bb1fc8) are in no
build (MDT_CIRCLE only, not in the source lists); each was syntax-checked
with the desktop build's flags. Adapted commits say what changed in their
message; picked ones keep the original message.

Port side (16b6d14):
- `mdt-sources.mk`: `-DMY_KONTROL`, mykontrol.o, mykontrol_protocol.o,
  virtual_input.o.
- Stage 1 fallbacks removed: `mdtinput.{h,cpp}`, `hostapp.cpp`,
  `kernel.cpp` as on master (no `PostShortcut()` / `TakeShortcut()` /
  `circle_take_shortcut()`), `hostcontrol.cpp` without the My Kontrol /
  virtual input guards (`go NAME` = `virtual_input_jump_func()` again).
  The Maschine Jam guards (`hostcontrol.cpp`, `hosthid.cpp`, `mdtjam.cpp`)
  stay until stage 3.
- `navigation.sim`: page buttons -> `UI_func_unified_sequencer` (METRO in
  between to leave the page), the sequencer page follows DRUMS (track 1's
  instrument), Browser then opens `UI_func_drums` (was MS1: the old
  pattern editor pages followed nothing). mykontrol.sim unchanged.

Builds: desktop OK; Circle OK (`kernel8-rpi4.img` 3046056 bytes,
`BUILD=<worktree>/build/circle-useq`, STDLIBHOME as in stage 1); Teensy
(`port/tools/teensy-build.sh`) OK for psram-capacitive and
progmem_capacitive, default and `-f "-D MY_KONTROL"`:
- default: psram-capacitive RAM1 free for local variables 114016,
  progmem_capacitive 102560
- MY_KONTROL: psram-capacitive 80608 (RAM1 padding 56 -> 32088: the
  ITCM grew past a 32 KB boundary), progmem_capacitive 97824.

Tests (`MDT_TEST_PORT=5120`, desktop headless):
- board.sim, navigation.sim, mykontrol.sim: PASS.
- jam.sim: FAIL as expected (stages 3 / 5): `FAILED: expect jam view scene`.
- drums.sim: FAIL as expected (stages 4 / 5): `FAILED: expect control drums bd 0`.

Flagged (also in the reimplementation list): Shift + M opens LIVE, not
its MTX mode; REC opens TRACK (the arpeggio page is gone); the sequencer
page follows only the five instrument kinds the mapping knows; tests can't
see the sequencer's tab.

Open problems / for review:
- The RAM1 cost of MY_KONTROL on psram-capacitive (32 KB of padding):
  more of mykontrol.cpp / mykontrol_protocol.cpp / virtual_input.cpp as
  FLASHMEM would likely bring it back under the boundary; not changed in
  the replay.
- REC / Shift + M mapping (UX decision, see the list).
- Not run on the Pi or with a real keyboard.
