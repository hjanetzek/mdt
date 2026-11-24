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

### Stage 3: APC and the Maschine Jam as APC

Upstream's `apc.cpp` was reworked for the unified sequencer (its APC
pattern editor uses `useq_*`).

| commit | action |
|---|---|
| 62a26b45, 2310453a Jam as APC mini mk2 (circle_ni.cpp, midi_devices.cpp) | pick / adapt to upstream's midi_devices.cpp |
| be3430b6 Maschine Jam as APC (MASCHINE_JAM, APC=2) | pick |
| 27a1db97 Jam's own controls (Play, Rec, < >, Step / Song / Mute modes, encoder, Tempo) | adapt what maps to upstream's APC modes; flag the rest |
| 96a2a2f0 APC song grid with apc() | drop (upstream fixed) |
| 6b2357f0 APC song: playing step pulses, outside the loop dimmed | adapt if upstream's APC song mode still exists, else flag |
| a116c609 APC song: loop range from the pads | same |
| 98497c7b Solo | reimplement (no solo in the engine, mute matrix page gone) |

The native Jam control (`jam_control.cpp`) is not part of this stage. With
MASCHINE_JAM built but `jam_control.cpp` gone, the Jam must still work as an
APC: keep `maschine_jam.cpp` (driver) building on its own.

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

## Stage reports

(appended by the stages)
