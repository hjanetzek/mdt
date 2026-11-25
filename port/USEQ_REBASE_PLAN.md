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
  1a1aa6dc, 2040197a, 2a5368be, 27e2709a, 2de78424, 3e3a4c29, 6bc8b265's
  Jam part). Stage 3 brought in a reduced control (Pad view, Mute view,
  transport, tempo, track selection, the tabs, BROWSE; see its report).
  Left out, to redesign on the unified sequencer (24 tracks, chains, song
  rows and parts, live tracks with layers, the grid, tape). Plan:
  `MASCHINE_JAM_WORKFLOW_PLAN.md`, needs a new mapping section; the
  reference test is `tests/host/disabled/jam.sim`:
  - **Scene view** (SONG; Maschine's project view): scene buttons = 8 song
    steps (focus; while playing a jump at the end of the playing step; two
    held: the loop), columns = tracks, rows = 8 chains (bright: played at
    the focused step, dim: the chain has patterns); a pad sets the track's
    chain at the focused step (again: none), an empty chain first gets the
    pattern shown; DUPLICATE + scene / chain pad: copy (seq_ops), CLEAR +
    scene / chain: clear; Shift + scene 1 / 2: undo / redo; D-pad: chains
    by 8, song steps by 8; encoder: the focused step.
  - **Arrange view** (SONG again, the song page): 8 song steps (rows) x 8
    tracks in chain colours, the playing step pulsing, the loop dimmed
    outside; two pads: the loop, one held long: that step, Shift + pad: loop
    off; SELECT + pad + encoder: the cell's chain, CLEAR + pad: empty; scene
    buttons: the song arranger's parts (song_arranger_request_part());
    D-pad / encoder: scroll, Shift + A: follow the playing step.
  - **Step view** (STEP, the pattern editor page) on the pattern shown:
    drum patterns rows 1-2 the 16 steps (sample colours, playhead), rows
    3-4 the velocities (pads cycle 127 / 96 / 64 / 32), rows 5-8 the kit's
    samples (a pad: active sample, heard; SELECT + step: its sample active);
    instrument / chord patterns: a piano roll 8 notes x 8 steps (D-pad
    notes / steps 1-8 / 9-16); scene buttons: the selected track's chain's
    patterns (Shift + A: follow the playing one); < >: the pattern before /
    after (DUPLICATE: copied there first); Shift + scene 5-8: transpose
    -1 / +1 / -12 / +12; CLEAR + step / CLEAR + STEP: step / pattern
    cleared, Shift + CLEAR: the FX columns; Shift + DUPLICATE: copy to the
    next empty pattern; Shift + SELECT: accent velocity; Shift + E:
    generate (mdtracker_generate_next()); the strips: velocities of steps
    1-8 (Shift: 9-16); Shift + STEP: MDT's APC pattern editor (dropped with
    the APC emulation).
  - **Live view** (STEP while the LiveSequencer had the input): the layers
    of tracks 1-8 (rows 1-4) and 9-12 (rows 5-8 left), the song layers
    (rows 5-8 right); a pad mutes (recorded to the song while
    song-recording), CLEAR deletes, Shift + CLEAR clears CC / pitch bend,
    DUPLICATE merges into the layer above; groups: the active track (Shift
    + A-D: 9-12); REC: the LiveSequencer's recording, Shift + REC / PLAY
    with REC: count-in; GRID + scene: the track's quantize (1/4 .. off);
    Shift + <: a metronome track, Shift + >: the grid song's loop.
  - **Live song view** (SONG there): the grid song; scene buttons = grid
    steps (focus; two: the playback range; CLEAR / DUPLICATE + scene), pads
    = the layers playing at the focused step (toggle); D-pad: steps by 8.
  - **STEP as a modifier**: + a chain's pad (Scene / Arrange) the Step view
    on that chain, + a pad in Mute the track's pattern, + a layer pad (Live
    views) the live drum / melodic pattern editor on that layer, + a group
    button the track's pattern; alone on the release the Step view.
  - **The Jam leading the screen both ways**: a page opened on the screen
    switched the Jam's view (song page -> Scene / Arrange, pattern editor
    -> Step, mute matrix -> Mute, live sequencer -> Live / Live song). Now
    only the Jam opens tabs; the SONG / STEP LEDs follow the tab.
  - **BROWSE** parts that needed the old views: + a Step view step its
    sample, + a live track's pad its instrument (LiveSequencer screens),
    alone in the Step view the active sample.
  - **REC as the Jam's own recording** (pad notes into the nearest step of
    the pattern shown): replaced by the unified sequencer's record arm.
  - **Synth view** (LXR_DRUMS): done in stage 4 on the reduced control
    (while the LXR Drums page is shown). Left: BROWSE alone in the Synth
    view (the LXR kits), the Jam leading to the page (it only follows it).
  - Mute view: the old one showed 8 tracks with the playing step on row 1;
    the new one shows a part's 12 tracks (no pending-mute timing choice:
    mutes are NOW).
- **seq_ops.cpp** (3b5fdc74): pattern / chain / song operations and undo for
  editors and controllers. Check what `unified_seq_tools` offers first.
- **Solo** (98497c7b): the engine has a per-track solo flag
  (`USEQ_TRK_SOLO`, honoured by `trackAudible()`, saved in songs) but no UI
  sets it; the Jam's SOLO sets it (one track at a time). The LIVE tab's
  MTX has no SOLO mode.
- **seq_track_output()** (ed80c3d1): replaced by `useq_track_dest()` and
  `useq_input_note()` in the Jam's Pad view; drop.
- **song_arranger_request_part()** (eeaf1be5): `useqEngine.requestPart()`
  exists; drop if the keyboard song zone uses it already.
- **LiveSequencer::notifyControllerChanged() / setSongMode()** (51c70992,
  4ed0d83f), the live pattern editors' layer parameter (ff025719): hooks of
  the removed live sequencer; equivalents in the unified sequencer's UI
  as needed by the new Jam control.
- **Song loop cases** (53c192f6), **msp[] bound** (upstream-fixes d293b848):
  the code is gone; check the unified sequencer's loop and instrument
  output for the same bugs.
- Tests: the old `jam.sim` is `tests/host/disabled/jam.sim` (not run);
  `jam_basic.sim` covers the reduced control. The APC emulation tests are
  gone with the emulation.

- **LXR Drums on 2.0.13** (stage 4), left out:
  - ~~`tools/lxr2mdt.py` writes the classic sequencer's files: rewrite its
    sequencer part for the unified sequencer's `useq.txt`~~ done
    2026-11-25 (stage 4 follow-up below); demo performances 90..96
    regenerated.
  - upstream's MIDI CC mapping (`midi_cc_params.h`, auto-learn): no LXR
    entries (the LXR channel keeps the LXR's own CC / NRPN map); would
    need an SCC value type for LXR parameters.
  - no on-screen keyboard instrument (VK_*) for LXR NOTE (the PATT tab's
    keyboard previews with DEXED 1 on an LXR NOTE track, the LIVE tab's
    KEYS shows its own name); no RA display panel entry.
  - the MIDI clock slave's tempo (`useqEngine.setBpm()` in the transport)
    does not reach the LXR's LFO sync (only `useq_set_bpm()` /
    `update_seq_speed()` do).
- **My Kontrol on the unified sequencer** (stages 2 / 3):
  - done in stage 3: REC arms recording, Shift + M opens LIVE in MTX
    (`useq_open_live()`), the keyboard follows every internal instrument,
    tests see the tab (`seq` control command).
  - left: preset steps for multisample, slices and granular (no presets of
    their own; the multisample presets file holds both instances); MIDI
    outputs and CV are not followed; the Analog Synths page edits ANALOG
    and TRIO of one instance: the keyboard follows the TRIO only when it
    came from a TRIO track / the Browser, else the ANALOG.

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

### Stage 3 (2026-11-24)

MDT `useq`: 801f6218..f8b155b3 (6 commits) on a796e424; parent `useq`:
b9824e1 (this stage's plan as changed by the user), a43a163 (port,
submodule pointer) + this report.

Jam / APC:

| commit | result |
|---|---|
| 62a26b45, 2310453a, be3430b6, 27a1db97, 96a2a2f0, 6b2357f0, a116c609 | dropped (user's decision): no APC emulation; upstream's apc.cpp as upstream has it |
| driver, squashed -> 7512c70a | `maschine_jam.cpp/.h`, `jam_control.h` from rebase-upstream's tip without the APC bridge (`jam_apc()`, `jam_apc_pattern()`, the APC layer and fader strips, `maschine_jam_led()`, `MIDI_BY_APC` / `MIDI_BY_JAM`, the APC=2 dependency): a small change (one section and its call sites); `jam_control_button()` returns nothing now. `midi_devices.cpp`: `maschine_jam_loop()` next to `mykontrol_loop()`. |
| control, squashed and reduced -> 107e8ff7 | `jam_control.cpp` rewritten from the final version, keeping what maps directly (below) |
| 98497c7b Solo | adapted into 107e8ff7: the engine's `USEQ_TRK_SOLO` flag |
| new: 801f6218 (port hook) | unified sequencer UI: `useq_open_live(mode)` (the LIVE tab in TRK / MTX / ...), `useq_page_tab()`, `useq_live_mode()` |
| new: 884dc05b (feature) | `virtual_input_jump_live()`, `virtual_input_instrument_page(dest)` (the page of a sequencer destination, its instance selected; used by the Jam's BROWSE and My Kontrol's Browser) |

The reduced Jam control (107e8ff7, `tests/host/jam_basic.sim`):
- Pad view (the pads show it under every tab): the selected track's
  instrument, a drum track's 16 samples bottom right 4 x 4 (D-pad: by 16,
  Shift: by 4), else a chromatic keyboard 8 notes a row (D-pad: octave,
  Shift: note; Shift + PAD MODE: the keyboard on drum tracks too). Notes go
  through `useq_input_note()`: played on `useq_track_dest()` of the selected
  track (transpose, arp while running, the arranger keyboard zones), recorded
  while REC is armed, step entry while stopped - as from a keyboard.
- group buttons: the track in the part the screen shows (LIVE tab: tracks
  13-24, SONG / CHAIN: 1-12, else the selected track's part; Shift + A-D:
  9-12 of the part); the sequencer's view is invalidated.
- SONG -> SONG tab, Shift + SONG -> LIVE tab, STEP -> PATT tab (the LEDs
  follow the tab shown).
- MUTE / SOLO held (or pinned with + SONG, which opens LIVE in MTX): the
  Mute view, a column per track of the part (1-8 top half, 9-12 bottom
  left; activity on the first row, pending mutes blink); pads / group
  buttons mute (`requestMute(t, ..., USEQ_MUTE_NOW)`) or solo (one track,
  the engine's flag).
- PLAY (handleStart / handleStop), Shift + PLAY restart, REC = record arm
  (as the page's REC: `useqRecorder.setArmed()`, status message), TEMPO +
  encoder, Shift + TEMPO tap (`seq_set_bpm()`, 50-240).
- BROWSE: + SONG load performance (Shift: save), + group button / a Mute
  view column the track's instrument page, + drum pad that sample's drum
  page, alone the selected track's page, again back; MDT's encoder and push
  there (Shift: left encoder).
- level meters, blinking / pulsing as before (driver).
- Left out (reimplementation list, each view described): Arrange, Scene,
  Step, Live, Live song views, STEP as a modifier, the strips, the page ->
  view following, seq_ops undo, the Jam's own REC, the LXR Synth view
  (stage 4).

My Kontrol (b1222d65, f8b155b3):
- REC arms / disarms recording (the TRACK tab no more); Shift + M opens
  LIVE in MTX (`virtual_input_jump_live(1)`).
- follow and Browser by destination codes: also MSP1 / MSP2, slices,
  granular, TRIO 1 / 2, ANALOG 1 / 2, Synth Drums, on their own pages and
  as the sequencer page's selected track; MIDI outputs / CV unfollowed.
- preset steps: TRIO / ANALOG built-in presets (`as_preset_step()` in
  UI.cpp, redrawn as a MIDI CC preset change), Synth Drums kits
  (`synth_drums_kit_step()` in synth_drums_page.h: the used global slots
  and 00 = the performance's kit, page redrawn if open); none for
  multisample, slices, granular.
- RAM1 (f8b155b3): all functions of mykontrol*, virtual_input,
  maschine_jam, jam_control FLASHMEM; My Kontrol's SysEx sent unframed
  through `send_sysex_add_term_bytes()` (linked anyway) instead of
  `send_sysex_buffer_has_term()` (136 bytes ITCM); the Jam's test command
  without `sscanf()` (FLASHMEM keeps a file's whole `.flashmem` section,
  so the unused test aid stayed linked and pulled newlib's scanf into ITCM).

Port side (a43a163): `MASCHINE_JAM` / `maschine_jam.o` / `jam_control.o` in
`mdt-sources.mk`; the Jam `__has_include` guards gone (`hostcontrol.cpp`,
`hosthid.cpp`, `mdtjam.cpp` as on master; the HID bridges unchanged);
host control `seq` (tab, LIVE view, track, transport, keys held) and
`seq track N` test aids; `mykontrol_sim.py` `expect control ...`; tests
as below.

Builds: desktop OK (no warnings in the changed files); Circle OK
(`kernel8-rpi4.img` 3059032 bytes, BUILD / STDLIBHOME as in stage 1; a
first attempt failed only because it ran next to a Teensy build, whose
temporary `MicroDexed-touch.ino.cpp` in the source directory make took for
a prerequisite: don't run the two at once); Android not built. Teensy
(`port/tools/teensy-build.sh`), RAM1 free for local variables:

| build | psram-capacitive | progmem_capacitive |
|---|---|---|
| default | 114016 (code 196552, padding 56) | 102560 |
| `-D MY_KONTROL -D MASCHINE_JAM`, before f8b155b3 | 80064 (code 198456, padding 30920) | 97280 |
| `-D MY_KONTROL -D MASCHINE_JAM`, final | 112800 (code 196584, padding 24) | 97248 |
| `-D MY_KONTROL`, final | 113344 | - |

Tests (`MDT_TEST_PORT=5120`, desktop headless):
- board.sim, navigation.sim, mykontrol.sim, jam_basic.sim: PASS.
- drums.sim: FAIL as expected (stages 4 / 5): `FAILED: expect control drums bd 0`.
- the old jam.sim: `tests/host/disabled/jam.sim`, not run.

Open problems / for review:
- ITCM on psram-capacitive with both controllers is 24 bytes under the
  32 KB boundary (default: 56): any ITCM code added later (stage 4's LXR
  engine) crosses it again; LXR's code should be FLASHMEM where it is not
  in the audio path.
- progmem_capacitive: MY_KONTROL / MASCHINE_JAM cost about 5.3 KB of RAM1
  variables there (psram: 1.2 KB); stage 2 saw the same for MY_KONTROL
  (4.7 KB). Not looked into (DTCM data, not ITCM).
- The Jam's group buttons change `useqSel.track` from outside the views:
  the LIVE tab keeps its 8-of-12 page (`page_`) until it is entered again,
  so a selected LIVE track 9-12 may be off its screen page.
- Solo: the Jam sets the engine's solo flag, which no screen shows (the
  mute matrix has no SOLO); whether the unified sequencer's UI should get
  it is a stage 5 / upstream question.
- Not run on the Pi, with a real Jam or a real keyboard.

### Stage 4 (2026-11-24)

MDT `useq`: f140d60a..5d7e9a37 (22 commits) on f8b155b3; parent `useq`:
5c81b28 (port, submodule pointer) + this report.

#### How upstream integrates its Synth Drums (D3 study)

Upstream's Synth Drums (LOOM-8) are built in unconditionally (the early
`SYNTH_DRUMS` flag is gone):

| what | upstream's Synth Drums | LXR Drums now |
|---|---|---|
| sources | `synth_drums/`: the engine (`synth_drums.cpp/.h`, LOOM-8's C files), the glue (`synth_drums_glue.cpp/.h`: audio connections, level, MIDI channel, notes, the kit stash), the page (`synth_drums_page.h`, included at the end of `UI.cpp`) | `lxr_drums/`: the glue (`lxrdrums.cpp/.h`) and the page (`lxrdrums_page.h`, included next to upstream's); the engine stays `third-party/Synth_LXR` |
| audio | `synth_drums_setup()` from `setup()` creates the connections: outputs 0/1 into the master mixers (the left output into the `_r` mixer: MDT's `_l` mixers feed the right output), 2 the reverb send, 3 / 4 the delay sends (slot 32) | `lxrdrums_setup()` the same way: the LO / HI mixes into `MASTER_MIX_CH_LXR` / `_LXR2` (left into `_r` as upstream; our old patch cords had it the other way round), the reverb send `REVERB_MIX_CH_LXR`, delay slots 35 / 36 (32..34 are taken now) |
| instrument | `USEQ_INS_SYNTHDRUMS` = 15 (the last code before the MIDI / CV destinations 16..64), in `useq_ins_list` after DRUM; view hint `USEQ_VIEW_SDRUM` (hits: notes are kit keys, `useq_sdrum_*()`, `useq_dest_is_kit()`) | `USEQ_INS_LXRDRUMS` = 67, appended after TRIO 2 / ANALOG 2 (65 / 66) as upstream appends, in `useq_ins_list` after SYNTHDRUMS; view INST (it is the chromatic note voice); the drums stay drum table entries, so no kit view of their own |
| sequencer output | `unified_seq_output.cpp`: `useq_resolve()` -> `synth_drums_midi_channel`, `useq_instrument()` -> `MIDI_INST_SYNTH_DRUMS`; the note reaches `handleNoteOn()` with `MIDI_DEVICE_INSTRUMENT(ins)`, the instrument takes it with `midi_for()` | the same: `lxrdrums_note_midi_channel`, `MIDI_INST_LXR_NOTE`; the General MIDI drums by channel through `MIDI_INST_LXR_DRUMS` |
| drum table | none: LOOM's "sample" model and the 909 cymbals read samples from the drum table (a knob is a drum table slot); the kit's keys are not in the table | our 7 tracks stay drum table entries ("LXR 1".."LXR 6 B", 90..96, notes 108..114): drum tracks, the drum MIDI channel and every drum UI play them like samples (our design: one drum pattern mixes samples and LXR voices; the original D3 question) |
| MIDI channel | `synth_drums_midi_channel`, default OFF, a row on the MIDI channels page, in its omni / duplicate checks, saved in the performance's `sequencer.json` | two rows "LXR DRUMS" / "LXR NOTE", default OFF, `lxr_drums_midi_channel` / `lxr_note_midi_channel` in `sequencer.json` (our old TODO: they were `#define`s 13 / 14; 13 collides with the stock performance's MSP 2) |
| mixer | one strip "SDR" / "SYNTH DRM" in row 2 (DRM, SDR, REV, MST), level 0..100 saved with the kit (`"level"`), meters | one strip "LXR" / "LXR DRUMS" (row 2 with 4 DEXED; row 1 with 2: there the info panel is too narrow for a third row 2 strip), the level of both mixes, saved with the kit; the LO / HI volumes moved to the page's GLOBAL view |
| page / menu | "Synth Drums" in the main menu after Drums; `virtual_input_instrument_page()`, the LIVE tab's jump, `ui_ra_panel.cpp`, the on-screen keyboard (`VK_SYNTHDRUMS`) know it | "LXR Drums" after Synth Drums, Load/Save > "LXR Kits", hidden "Save LXR Kit" (conditions `COND_lxr_drums` / `COND_hide`: the same menu ids without LXR_DRUMS); the two page jumps; not in the RA panel, no VK instrument |
| kits | `/PERFORMANCE/N/synthdrm.json` under the load option `perf_synthdrums` (Load Perf.'s SYNTH DRUMS), global presets `/SYNTHDRUMS/pbNN.json` with a stash of the performance's kit; code in `dexed_sd.cpp` | `/PERFORMANCE/N/lxrdrums.json` under a new option `perf_lxrdrums` (LXR DRUMS in the free LIVESEQ DATA place; default options 0xFFF), kit banks `/LXRKITS/BANK/NN-NAME.snd` (LXR kit files); code in `dexed_sd.cpp` |
| MIDI CC | `midi_cc_mapping.h` / `midi_cc_params.h`: CC ids 187..210 (knobs, key settings) of the selected key, auto-learn on the page | not mapped: the LXR Drums' channel keeps the LXR's own CC / NRPN map (about 250 parameters, as the hardware); an SCC entry needs a new value type (reimplementation list) |
| controllers | My Kontrol: follow and kit steps (`synth_drums_kit_step()`) | My Kontrol: follows LXR NOTE tracks and the page, kit steps over all banks (`lxrdrums_kit_step()`); the Jam's Synth view |
| Teensy memory | everything in flash (`SD_CODE`, `update()` too), state in PSRAM (`SD_EXT`), tables `SD_DATA` | MDT side all FLASHMEM (the page's editors are named functions: lambdas would be ITCM code); the engine as before (code in ITCM, state and audio tables in DTCM, wavetables / menu tables in flash, the FX buffer in RAM2): see the memory numbers |

#### Picked / adapted / squashed / dropped

| commits | result |
|---|---|
| Synth_LXR 41890418, dcf1d78e, 29d1a796, 4c8eedf7, ac2695ba, c994c556, 9450fe97, 2460b46e, e4fd3867 | picked -> f140d60a..f83697f0 |
| 79dac2c2, 3ded4e90 (their `third-party/Synth_LXR` part) | split off as Synth_LXR commits 71f2c012, 23c2464b: b698e626 (kit morph) builds on them and did not apply without; their MDT part went into the squash below |
| Synth_LXR b698e626, 7277c8d9, 6227299c, 656bd604, a2c97476 | picked -> 24289744..8c6b88ab; `third-party/Synth_LXR` is identical to rebase-upstream's |
| 65c1f7b4 JSON buffer | picked as a bug fix -> d406bdc4 (upstream had 48000 for MDT_CIRCLE only; the error code instead of `c_str()`, which is ITCM code on the Teensy) |
| a7ccce1c, d5832e9e, bd040453, 64ccbd93, d86f8a76, 79dac2c2, 3ded4e90, d06ef826, 52388584, 7cbcae93, e1c70007, 61f623de | squashed and adapted -> 57eea542 "LXR Drums (LXR_DRUMS)": each needed adapting to 2.0.13 (menu, mixer, drum note path, `dexed_sd.cpp`), and the later ones rewrote the earlier ones' code (kits -> banks, one mix -> LO / HI, ...); D1 renames and the D3 pattern applied (above) |
| fc495842 instrument 10 | adapted -> e19e8b85: `USEQ_INS_LXRDRUMS` (67) on the unified sequencer's output; `MDT_INST_SYNTHDRUMS` and the classic sequencer hooks gone |
| 6bc8b265 Jam / APC | Jam part adapted -> 9ebbf6fa (the Synth view on the reduced control, while the LXR Drums page is shown); APC part dropped (our APC work is gone), with it `synthdrums_edit_voice()` and its test |
| new | 99b7975c (Teensy RAM1): `UI::handle_input()` in flash (`.flashmem.inline`): the three LXR menu entries exist in every build (128 bytes ITCM: LCDMenuLib2's generated functions and constructors), which pushed the default psram-capacitive build over a 32 KB ITCM boundary |
| new | 5d7e9a37: My Kontrol follows LXR NOTE / the page, kit steps |

Instrument code: 67 (`USEQ_INS_LXRDRUMS`, "LXR NOTE" / "LXR"), the default of
D2: the codes 0..15 are full (15 is the Synth Drums), 16..64 are MIDI / CV
destinations that saved patterns use, and upstream appended TRIO 2 /
ANALOG 2 as 65 / 66 after them; 67 is the next. It is the note voice only:
the drums play as drum table entries on drum tracks, so a kit view (as
`USEQ_VIEW_SDRUM`) was not needed.

Renames (D1, no compatibility): "Synth Drums" -> "LXR Drums" (menu, page
title, mixer "LXR" / "LXR DRUMS", MIDI channels rows "LXR DRUMS" / "LXR
NOTE", Load Perf. "LXR DRUMS"); `UI_func_synth_drums` / `_save_synth_kit` /
`_synth_kits` -> `UI_func_lxr_drums` / `_save_lxr_kit` / `_lxr_kits`;
`synthdrums_*` -> `lxrdrums_*` (`*_sd_synthdrums_*` -> `*_sd_lxrdrums_*`);
`synthdrums.h/.cpp`, `ui_synthdrums_impl.h` -> `lxr_drums/lxrdrums.h/.cpp`,
`lxr_drums/lxrdrums_page.h`; `isSynthDrum()` / `NUM_SYNTH_DRUMS` /
`SYNTH_DRUMS_FIRST` -> `isLxrDrum()` / `NUM_LXR_DRUMS` / `LXR_DRUMS_FIRST`;
drum table "Synth 1".."Synth 6 B" -> "LXR 1".."LXR 6 B"; files
`synthdrums.json` -> `lxrdrums.json`, `/SYNTHKITS` -> `/LXRKITS`; JSON keys
`lxr_drums_midi_channel`, `lxr_note_midi_channel` (new); control command
`drums` -> `lxr`; `tools/synthkits.py` -> `tools/lxrkits.py`. Kept:
`LXR_DRUMS`, the `lxr_drums` audio object, Synth_LXR's own names.

Port side: `mdt-sources.mk` (lxrdrums.o, lxr_engine.o, synth_lxr.o, VPATH
`lxr_drums` and `Synth_LXR/src`, `-DLXR_DRUMS`, `LXR_INCLUDE`), the
`lxr_engine.o` rules in `Makefile` and `HostCore.cmake` (as on master);
`kernel.cpp` / `hostcontrol.cpp`: control command `lxr`; host control `seq
dest N` (test aid: the selected track's internal instrument); `drums.sim`
rewritten; `lxr2mdt.py` (kit file / keys; its sequencer part is not for
2.0.13, see below), `lxrkits.py`, `README.md`, `LXR_DRUMS_PLAN.md`,
`LXR_PATTERN_CONVERTER.md`.

#### Teensy memory

RAM1 free for local variables (`port/tools/teensy-build.sh`):

| build | psram-capacitive | progmem_capacitive |
|---|---|---|
| before (stage 3), default | 114016 (code 196552, padding 56) | 102560 |
| before, `-D LXR_DRUMS` (no LXR code yet) | 114016 | 102560 |
| before, `-D LXR_DRUMS -D MY_KONTROL -D MASCHINE_JAM` | 112800 (code 196584, padding 24) | 97248 |
| after, default | 113952 (code 196360, padding 248) | 102496 |
| after, `-D LXR_DRUMS` | 58176 (code 224728, padding 4648, variables 236736) | 42624 (code 218600, variables 252288) |
| after, `-D LXR_DRUMS -D MY_KONTROL -D MASCHINE_JAM` | 52864 (code 224760, padding 4616) | 41408 |
| after, `-D MY_KONTROL -D MASCHINE_JAM` | 112736 (code 196408, padding 200) | - |

RAM2 with LXR_DRUMS: +64 KB (the FX bus buffer): psram-capacitive 212000
free for malloc (was 277536), progmem_capacitive 166560 (was 232096).

What LXR_DRUMS costs in RAM1 (psram-capacitive, from the ELF):
- ITCM +28.4 KB, all of it the engine (MDT's side is flash): about 18 KB
  the audio path (voices, oscillators, filters, envelopes, the mixer, the
  FX bus and plain delay), about 10 KB setters, init and parameter info
  (`midiParser_ccHandler` 4.5 KB, `parameterArray_init` 2.6 KB,
  `lxr_engine_param_text` 0.9 KB, `slot_setRoleParameter`, `kitEngines_*`,
  `menu_*`, the `*_init` functions). It crosses into a 7th 32 KB ITCM block
  (6 blocks end at 196608): moving only the non-audio code to flash would
  not give the block back (code about 215 KB is still above it). Getting
  under the boundary again needs the engine's audio path in flash too, as
  upstream runs its whole Synth Drums from flash - not done: it needs a CPU
  measurement on Teensy hardware first (the LXR's own firmware runs its
  hot code from ITCM). For the user to decide.
- DTCM +23 KB variables: the engine's state (about 10.5 KB: `voiceSlots`
  4.3 KB, `parameterArray` 2 KB, `menu_voicePages` 1.3 KB, ...) and const
  tables read in the audio path (about 11 KB: `sine_table` 8 KB, the
  distortion tables 2 KB, note frequencies), the drum table +0.5 KB.
- For comparison: on circle-port (2.0.1 with APC) LXR left 26 KB
  (psram-capacitive) / 18 KB (progmem_capacitive) free.

#### Tests

`MDT_TEST_PORT=5120 port/tests/host/run.sh`, desktop headless: board.sim,
drums.sim, jam_basic.sim, mykontrol.sim, navigation.sim: PASS.

`drums.sim` on the unified sequencer: the drum MIDI channel plays LXR 1 /
LXR 4; the Jam's Pad view scrolled to sample 90 plays them into the
sequencer's input; recorded with REC while playing and played back by the
sequencer (the old test programmed the classic Step view instead); a track
set to instrument 67 (`seq dest 67`) plays the note voice from the Jam's
keyboard; the MIDI channels (off, then 13 / 14); CC / NRPN, kits with the
performance, `.snd`, the page and its editors, the Jam's Synth view, engines,
DJ filter, note voice by MIDI, morph, sends, FX bus, mixes, volumes and
the level with the performance. No longer tested: the APC fader lookup
(`drums voice`, the code is gone). Not tested: the mixer page's LXR strip
by touch (screenshot checked), the Load Perf. button.

Builds: desktop OK; Circle OK (`kernel8-rpi4.img` 3263992 bytes, BUILD /
STDLIBHOME as in stage 1); Teensy psram-capacitive and progmem_capacitive
OK with all flag sets above (no warnings in the new code). Not run on the
Pi, the Teensy or with real controllers.

#### What the user has to regenerate

- Kit banks: `/SYNTHKITS` is not read any more: `tools/lxrkits.py ...
  --image host/sd.img` and `--pi` (writes `/LXRKITS`; README "LXR kit
  banks"). The format is unchanged, so renaming the folder on a card works
  too.
- Performances with LXR kits: `synthdrums.json` is not read
  (`lxrdrums.json` now, same format plus `"level"`); MIDI channels for the
  LXR Drums are off until set (they were 13 / 14).
- Demo performances (`tools/lxr2mdt.py`): not possible yet: the tool
  writes the classic sequencer's files, which 2.0.13 does not read (only
  kit and tempo load). Its sequencer part needs rewriting for `useq.txt`
  (reimplementation list).

#### Open problems / for review

- RAM1: LXR_DRUMS costs a 7th ITCM block on psram-capacitive (free 58 KB
  instead of 114 KB; 53 KB with both controllers). Engine in flash (as the
  Synth Drums) or keep it in ITCM: a decision after measuring the CPU on
  a Teensy.
- Naming and the licence: `LXR_DRUMS_PLAN.md` noted that the LXR
  firmware's section 7 trademark term asks not to use "LXR" as a product
  name in the UI; D1 puts "LXR" into menu, page and mixer labels. To check
  against `third-party/Synth_LXR/NOTICE.md` before upstreaming.
- UI changes beyond the rename: the mixer page has one LXR strip (the LO /
  HI volumes moved to the page's GLOBAL view), the GLOBAL view is two
  columns, Load Perf. has an LXR DRUMS button, the MIDI channels page two
  rows. The menu ids from 17 on moved (+1, +2 after "LXR Kits"); the startup
  page setting has its own codes, the port's tools open pages by name.
- Without a kit view, an LXR NOTE track records chromatic notes; the
  drums are recorded on drum tracks (by note 108..114).
- Left out (reimplementation list): `lxr2mdt.py` on `useq.txt`, MIDI CC
  mapping entries, a VK instrument, the RA panel, the MIDI clock slave's
  tempo for the LFO sync.

### Stage 4 follow-up (2026-11-25): LXR kits with old performances, lxr2mdt.py on useq.txt

- Bug (user, Pi): switching performances did not change the LXR kit. Cause:
  the Pi's performances (the 2026-11-03 demo fill 0..96 and user saves) all
  have the kit as `synthdrums.json`, the name before the D1 rename; the
  load path itself works (checked on the desktop and the Pi with
  `lxrdrums.json`: Load Perf., PREVIEW and the startup performance all go
  through `load_sd_performance_json()` -> `load_sd_lxrdrums_json()`), so
  every old performance loaded the init kit. 2.0.13 imports the old
  sequencer data of such performances itself (`useq_performance_load()` ->
  `useq_import_old()`: the stage 4 report's "2.0.13 does not read them" was
  wrong, they play their patterns), so the kit was the only part lost. Fix
  MDT a2f17702: `synthdrums.json` is read when there is no
  `lxrdrums.json` (this relaxes D1's "no backward compatibility" for the
  kit file only). Test: `drums.sim` loads two performances with different
  kits through the Load Perf. page and an old `synthdrums.json` (host
  control `sdmv`); without the fix it fails at the old file.
- `tools/lxr2mdt.py` writes `useq.txt` (LXR_PATTERN_CONVERTER.md): an LXR
  pattern is a song row, per track a chain of one pattern (unrolled to the
  pattern's bars), per-step probability as the notes' chance, drum hits
  108..114 on SONG tracks 1-7 (instrument DRUM; LXR NOTE 67 not used: the
  old converter never used instrument 10 either), `sequencer.json` as 2.0.13
  saves it (LXR channels written as off), the old sequencers' files neither
  copied nor left on the card; `--name`, `--fill ... --only A B`.
- Regenerated on the Pi: 90..96 (the converter's slots; same patterns,
  kits and names as before). 97..99 left as they are: user saves (MDT
  files of Hrtlev 07-10 with kit Stomp), not converter output; they keep
  their kit with the fix. A whole new `--fill 0 99` would number the
  collection differently (100 patterns per performance: e.g. "DLCprj
  00-15" in one, 84 performances in all).
- Builds / tests: desktop; `MDT_TEST_PORT=5120 port/tests/host/run.sh`
  board, drums, jam_basic, mykontrol, navigation PASS; Circle
  `kernel8-rpi4.img` 3264056 bytes (not deployed). No Teensy build (no
  Teensy-only code touched).
