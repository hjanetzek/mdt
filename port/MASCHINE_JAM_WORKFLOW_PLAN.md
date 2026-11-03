# Maschine Jam workflows in MDT: comparison and plan

The Jam today pretends to be an APC mini mk2 (`maschine_jam.cpp`, flag
`MASCHINE_JAM` with `APC=2`, see `MASCHINE_JAM_PLAN.md`), plus a few
controls of its own (transport, tempo, D-pad, Step/Song/Mute → APC modes).
That gets the APC's views but none of the Jam's workflows. This plan compares
the Jam's workflows (`MASCHINE_JAM_WORKFLOWS.md`) with MDT's two sequencers
(manual: Sequencer, New Pattern Editor, LiveSequencer, Song Mode, APC
chapters) and proposes a **Jam-native control** in MDT, with its own views and
LED drawing instead of the APC emulation.

## 1. The two models side by side

| Maschine | MDT classic sequencer (LSDJ style) | MDT LiveSequencer |
|---|---|---|
| Group A–H | **Track 1–8** (`seq.track_type`, `seq.instrument`) | Track 1–12 (`trackSettings[t].device/instrument`) |
| Sound 1–16 of a group | Drum samples of the kit (`drum_config[]`), any of them on a drum track | Drum slots of the drum editor (12) |
| Pattern of a group | **Chain** (up to 16 patterns, `seq.chain[32][16]`, with `chain_transpose`) for the song; a **pattern** is 16 steps, one note per step (`note_data`, `vel`, `fx_*`, 32 patterns) | **Layer** 1–4 of a track (`layerMutes`, `layerCount`), a 1/2/4/8-bar loop of free-timed events |
| Scene | **Song step**: one chain per track (`seq.song[8][64]`) | **Grid song step**: which layers play per track (`gridStep(step, track, layer)`, 32/64 steps) |
| Scene trigger (quantized) | **Song arranger part** 0–9 (start/end/continue step, `song_arranger_requested_part`, switches at pattern end or song step end) | — (grid playback range only) |
| Song / loop range | `seq.loop_start/loop_end` (song steps) | `gridPlaybackStartStep/EndStep`, `gridLoopEnabled` |
| Step grid / quantize | fixed 1/16 (pattern length 16 − `pattern_len_dec`) | per track `quantizeDenom` (1/4 .. 1/64, triplets, off) on record and in the piano roll |
| Mute / solo | `seq.track_mute[8]`, `seq.mute_mode` (real time / next pattern / song step); no solo | layer mutes; mute automation recorded to the song |
| Record | `seq.recording` (live into the active pattern), step record (`step_recording`, `auto_advance_step` keep/auto/stop) | REC + start with count-in, step recorder, merge / delete / clear PB / clear CC layers |
| Pattern edit tools | clear, clear all, copy, swap, fill 1/4–1/16, transpose ±36, clear FX/notes, scale quantize, generate (bass/melody/arp, seed), per-step FX | fill notes, quantize (+ undo), layer copy/paste in the drum and melodic editors |
| Undo | none | quantize undo only |
| Tempo | `seq.bpm` (50..240), no tap tempo (only MDTX OLED code) | follows `seq.bpm` |
| Metronome / count-in | none | count-in, metronome track (`AddMetronome`) |
| Lock snapshots | none | none |
| Note repeat / arp | arp is a track type (chord/arp patterns) | arp tool from a source track |

Two differences shape the design:

1. **A classic step holds one note** (chords only as chord type on chord
   tracks). Maschine's step mode (one row per sound, several sounds per step)
   does not fit; the step view must show 16 steps with a sample each, like the
   APC editor, not a sound × step grid.
2. **MDT songs are a timeline** of 64 song steps per track, Maschine scenes
   are free slots arranged later. A song step is still exactly a scene (a row
   of chains), so the Jam's SONG view maps cleanly onto "edit / trigger song
   steps"; the timeline overview (today's APC song view) stays as a second view.

## 2. Workflow comparison

Status: ✅ exists in MDT, 🟡 exists but needs an API or small change for the
Jam, ❌ missing in MDT (new feature or left out).

| Jam workflow | MDT equivalent | Status | Proposed Jam mapping |
|---|---|---|---|
| Play / Stop | `handleStart/Stop` | ✅ (done) | PLAY |
| Restart from loop start | stop + start at `loop_start` | 🟡 | Shift + PLAY |
| Record | `seq.recording`; LiveSeq REC | ✅ (classic done) | REC; in Live view: LiveSeq record |
| Count-in | LiveSeq `startCountIn` | 🟡 LiveSeq only | Shift + REC (Live view) |
| Tempo | `seq.bpm` | ✅ (done) | TEMPO + encoder |
| Tap tempo | — | ❌ small | Shift + TEMPO (average of the last taps, in MDT) |
| Metronome | LiveSeq metronome track | 🟡 LiveSeq only | Shift + < (Live view) |
| Loop on / off | `loop_start/end`; `gridLoopEnabled` | 🟡 | Shift + > toggles (keeps the last range) |
| Loop range | song step range | ✅ (done on pads) | hold one scene, press another (Scene view); two pads (Arrange view, done) |
| Step grid 1/4..1/32 | LiveSeq `quantizeDenom` | 🟡 | GRID + scene 1–8 (Live view): 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/64, off |
| Rec mode | `auto_advance_step` | ✅ | Shift + GRID cycles keep / auto / auto-stop |
| Select group | `seq.selected_track`; LiveSeq `setActiveTrack` | ✅ | Group A–H; LiveSeq tracks 9–12: Shift + Group E–H... see §4.6 |
| SELECT + pad (focus without sound) | — | ❌ trivial | SELECT held + pad |
| Pad mode (play sounds) | MIDI input to the track's instrument | 🟡 | PAD MODE: 4×4 drum pads of the kit |
| Keyboard mode, scale | virtual keyboard; scale list of QUANTIZE | 🟡 | Shift + PAD MODE: in-scale isomorphic grid |
| Note repeat | — | ❌ | later (Jam-side timer on `seq.bpm`) |
| Step mode | APC pattern editor; tracker | 🟡 | STEP: native drum step view (§4.3) |
| Pattern parts + FOLLOW | chain positions of the track | ✅ data | scene buttons = patterns of the track's chain; Shift + A = follow |
| Piano roll | tracker; piano roll preview | 🟡 | Shift + STEP: 8 pitches × 8 steps, D-pad for steps 9–16 and octave |
| Accent | velocity | ✅ | Shift + SELECT toggles accent velocity for new steps |
| Quantize / 50 % | (classic is on the grid); LiveSeq quantize | 🟡 | Shift + scene 3 in Live view: quantize the active layer; scene 4 unused |
| Transpose semitone / octave | `_mdt_action_transpose_pattern` (static) | 🟡 | Shift + scene 5–8 on the shown pattern |
| Double pattern | — (16 steps fixed) | ❌ | not mapped; Shift + DUPLICATE = copy pattern to the next free slot and show it |
| Variation | GENERATE (style, density, seed) | 🟡 | Shift + E: generate again with the next seed (instrument patterns) |
| Clear sound / pattern / scene | clear pattern; song cell = 99 | 🟡 | CLEAR + step pad / STEP button / scene / chain pad |
| Clear automation | CLEAR COL: FX only; LiveSeq clear CC / PB | 🟡 | Shift + CLEAR (+ target) |
| Duplicate pattern / scene / group | copy pattern; copy song step; copy chain | 🟡 | DUPLICATE + source, then targets (several in a row) |
| Pinning | — | ❌ trivial | mode button + SONG |
| Undo / redo | — | ❌ | Shift + scene 1 / 2: one level for edits made from the Jam |
| Create scene / choose pattern per group | `seq.song[t][step] = chain` | ✅ data | Scene view (§4.2) |
| Trigger scene (quantized) | arranger parts (queued at pattern / step end) | ✅ / 🟡 | Scene view: scene button = queue a jump to that song step; Arrange view: scene buttons = parts 1–8 |
| Duplicate / clear scene | — | ❌ small | DUPLICATE / CLEAR + scene |
| Pattern length | `pattern_len_dec` (global) | 🟡 | not mapped (global, rarely changed) |
| Mute / solo groups | `track_mute`, `mute_mode`; no solo | 🟡 | MUTE / SOLO held (or pinned) + Group; LiveSeq layer mutes on pads |
| Choke | `panic_dexed_current_instance`, `allNotesOff` | 🟡 | Shift + MUTE: all notes off |
| Level / pan / sends on strips | APC fader modes for drums; mixer page | 🟡 | strip modes (§4.7), later |
| Lock snapshots | — | ❌ | later: mute snapshots only (LOCK + scene) |
| Notes mode, Perform FX, Auto | — | ❌ | left out |
| Save | performance save | ✅ | Shift + G, press twice to confirm |
| Level meters | master peaks | ✅ (done) | keep |

## 3. Architecture

- **`maschine_jam.cpp` becomes the driver only:** HID report decode, LED
  buffers and palette, strips, level meters, the `jam` test command. It
  exposes LED setters (`jam_pad(x, y, colour)`, `jam_scene()`, `jam_group()`,
  `jam_light()`) and passes button / encoder / strip events to the control.
- **New `jam_control.cpp/.h` (MDT, flag `MASCHINE_JAM`):** the workflow layer.
  - A small **view table**: `{ enter, draw, update, pad, scene, group, encoder,
    strip }` per view; `draw` repaints everything, `update` is called every
    loop and repaints only what changed (playhead, mutes), like
    `apc_song_update()` today.
  - **Modifier state** for the held buttons (Shift, Select, Clear, Duplicate,
    Mute, Solo, Tempo, Grid) and pinning.
  - **Target sequencer:** the Live views when the LiveSequencer page owns the
    MIDI input (`getData()->processMidiIn`), the classic views otherwise.
  - The Jam's views are independent of the screen (a second monitor, like the
    APC) but **follow page opens:** the pattern editor or tracker page opens
    the Step view, the song page the Arrange view, LiveSequencer the Live view.
- **No APC emulation:** `MASCHINE_JAM` no longer needs `APC=2`, and
  `maschine_jam_led()` / the `apc()` hook go away. The APC code keeps working
  for a real APC. The emulation stays in git history; during the move a flag
  can keep it for side-by-side checks until the Step view has caught up.
- **Shared sequencer operations, `seq_ops.cpp/.h`** (new, MDT, unconditional):
  the pattern operations now `static` in `ui_mdtracker.cpp` (clear, copy,
  swap, fill, transpose, clear columns, scale quantize, generate) move here
  with the pattern as a parameter; the tracker calls them. New song
  operations: set a cell, copy / clear a song step, copy a chain, and
  `seq_request_song_step(step)`, applied in `handle_pattern_end_in_song_mode()`
  the way arranger part changes are. A one-level undo buffer
  (`seq_undo_save_pattern / _song`) for edits from the Jam.
- **Screen sync:** edits from the Jam must redraw the open MDT page. The song
  page already has `apc_song_step_changed()`-style hooks; add one
  `seq_data_changed()` notification (a flag that the song, pattern editor and
  tracker pages check in their loop) instead of calling page functions from
  the Jam.
- **Notes from the pads** go through the same input path as a USB keyboard
  (`handle_generic()` with a non-APC source), so LiveSeq routing to the active
  track, classic `seq.recording`, step record and the chord arranger all work
  unchanged. Velocity: a default (100) and the accent velocity.
- **LiveSequencer** through its public API (`setLayerMuted`,
  `trackLayerAction`, `setActiveTrack`, `start/stop/startCountIn`,
  `getData()`), adding accessors where a field is only reachable through the
  data struct.

## 4. Views and mappings

Common to all views: PLAY, Shift + PLAY restart, REC, TEMPO + encoder,
Shift + TEMPO tap, Shift + > loop on/off, Shift + SONG song / pattern loop
(`seq.play_mode`), level meters. Group buttons = track select unless a
modifier is held. Mode LEDs: Song, Step, Pad Mode lit for the current view;
Mute / Solo lit while held or pinned.

**D-pad and encoder as on the Jam (decided):** they work the Jam's views only
and no longer act as MDT's encoders and buttons (today's `virtual_input`
mapping goes). The D-pad scrolls what the view shows (song steps, chain
banks, sample banks, piano roll steps and octaves); the encoder changes the
value in focus (SELECT + pad, a held scene, TEMPO, GRID), and Shift + encoder
in finer steps. BROWSE is a modifier for sound pages (§4.8); only on a page
it opened is the encoder MDT's. MDT's screen is used otherwise with its own
encoders and touch.

**The Jam follows the screen (decided):** opening a page switches the Jam's
view (§3), so the screen and the Jam show the same thing; the Jam's mode
buttons switch its view without changing the page.

### 4.1 Arrange view (SONG pressed again; follows the song page)

Today's APC song view, drawn natively: rows = 8 song steps, columns = tracks,
chain colours, the playing step pulsing, steps outside the loop dimmed.

- Loop: two pads in different rows; hold one 0.5 s = one step; Shift + pad
  clears (as now).
- SELECT + pad, then the encoder: change that cell's chain (99 = empty).
  CLEAR + pad: empty the cell.
- D-pad up/down: scroll the 64 steps by 8 (the encoder with nothing held:
  by 1).
- **Scene buttons = arranger parts 1–8** (lit when defined, bright for the
  playing part, blinking when queued): press = request that part
  (`song_arranger_requested_part`), the arranger switches at the next pattern
  or song step end. Dark when the arranger has no parts.

### 4.2 Scene view (SONG; Maschine's project view)

Columns = tracks 1–8 (group buttons below), rows = 8 chains (D-pad up/down:
chains 9–16, 17–24, 25–32). Scene buttons = 8 song steps (D-pad left/right:
the 8 before / after; Shift + scene stays UNDO / REDO as printed).

- Pad colours: bright = the chain this song step plays on that track,
  dim = a chain with content, off = empty chain. The focused song step's scene
  button is white, the playing one pulses green, loop steps lit dim.
- **Pad:** set `song[track][step]` to that chain; the bright pad again: empty
  (99). An empty chain slot first gets the shown pattern (see the Step view)
  as its only entry, so a new chain plays at once (Maschine's "unlit pad
  creates a pattern").
- **Scene:** focus that song step; while playing also queue a jump there
  (`seq_request_song_step`). SELECT + scene: focus only.
- Hold a scene, press another: loop range. DUPLICATE + scene, then targets:
  copy the song step. CLEAR + scene: empty the song step.
  DUPLICATE + chain pad, then target pads: copy the chain. CLEAR + chain pad:
  clear the chain.

### 4.3 Step view (STEP; follows the pattern editor and tracker pages)

For the shown pattern (`seq.active_pattern`), drum and slice patterns:

- Rows 1–2: steps 1–8 and 9–16; colour = the step's sample, the playhead a
  white cell. Rows 3–4: velocity of each step as brightness (blue).
  Rows 5–8: 32 samples of the kit (D-pad up/down for the next 32); the active
  sample pulses.
- **Sample pad:** play it and make it active; SELECT + sample pad: active
  without sound. **Step pad:** insert the active sample; the same sample again
  clears (MDT's tracker rule). CLEAR + step pad: clear the step.
  Shift + SELECT: accent on / off (new steps at accent velocity).
- **Scene buttons = the patterns of the selected track's current chain**
  (lit if present, pulsing while playing): press shows that pattern.
  Shift + A (follow): the view follows the playing pattern of the track.
  < / > = previous / next pattern number, in any chain or none.
- Shift + scene 5–8 = transpose −1 / +1 / −12 / +12 (pitched samples only on
  drum patterns, as the tracker does). Shift + scene 1 / 2 = undo / redo.
- CLEAR + STEP: clear the pattern. Shift + CLEAR: clear the FX columns only.
  DUPLICATE + < / >: copy the pattern to the previous / next slot and show it.
  Shift + DUPLICATE: copy to the next empty slot and show it.
- Strips: velocity of steps 1–8 (Shift: 9–16), the bars showing the value.

### 4.4 Piano roll (Shift + STEP; instrument and chord patterns)

8 pitch rows (in the scale chosen with QUANTIZE, chromatic by default; root
notes white) × 8 steps; D-pad left/right = steps 1–8 / 9–16, up/down = one
octave (Shift: one scale step). A pad sets that step's note (a step has one
note, so the step's old note moves); the lit pad again clears the step.
Chord patterns: the pad sets the root, SELECT + pad + encoder the chord type.
Latch (tie) steps show dim; CLEAR + pad clears. Scene buttons, follow,
transpose and undo as in the Step view. Shift + E: GENERATE with the next
seed and the last style / root / density.

### 4.5 Pad and keyboard view (PAD MODE / Shift + PAD MODE)

- Drum track: the bottom-right 4×4 = 16 samples of the kit (D-pad: next 16);
  the other pads dim. Instrument / chord / arp track: an isomorphic keyboard in
  the scale, rows a fourth apart, root white, D-pad up/down = octave.
- Notes go to the selected track's instrument through the input path (§3),
  so REC records into the classic pattern and the LiveSeq active track.
- NOTE REPEAT held: repeat the held pads at 1/16 (scene buttons 1–8 choose
  1/4 .. 1/32T), later.

### 4.6 Live views (when LiveSequencer owns the input)

**Layers (STEP or PAD MODE in Live):** rows 1–4 × columns 1–8 = tracks 1–8,
layers 1–4; rows 5–8 × columns 1–4 = tracks 9–12, layers 1–4; rows 5–8 ×
columns 5–8 = song layers 1–4. Off = empty, dim = muted, bright = playing,
red = recording into.

- Pad: mute / unmute the layer (`setLayerMuted`, recorded to the song while
  song-recording, as on the touch screen).
- Group A–H: active track 1–8; Shift + Group A–D: tracks 9–12.
- REC: record into the active track (next free layer); Shift + REC: with
  count-in. Shift + <: metronome.
- CLEAR + pad: delete the layer. Shift + CLEAR + pad: clear CC, then PB.
  DUPLICATE + pad: merge the layer into the one above (LiveSeq's merge).
- GRID + scene 1–8: the active track's quantize (1/4, 1/8, 1/8T, 1/16, 1/16T,
  1/32, 1/64, off); Shift + scene 3: quantize the active layer now (undo:
  Shift + scene 1, while stopped, as LiveSeq allows).

**Grid song (SONG in Live, grid song mode):** the same pad layout, but per
song step: scene buttons = grid song steps (Shift + scene: next 8), pads =
`gridStep(step, track, layer)` on / off for the focused step. Hold a scene and
press another: `gridPlaybackStart/EndStep`; Shift + >: `gridLoopEnabled`.

### 4.7 Mute, solo, strips

- **MUTE held** (or pinned with + SONG): group buttons show and toggle
  `track_mute` (full = audible, dim = muted); the grid: a column per track
  in its colour (pads mute too), the top row lights on the track's notes.
  In Live: the layers view.
- **SOLO held:** group = solo that track; again: off. Solo is MDT state
  (`seq.solo_track`, 99 = none, `seq_track_audible()` in `sequencer.cpp`):
  the solo overrides the mutes, which stay as they are. The **touch mute
  matrix page has solo too (decided):** a SOLO mode button left of REAL
  TIME / NEXT PATTRN / SONG STEP; with it on, touching a track solos it.
  The APC mute matrix shows it as well.
- **Mute timing:** `seq.mute_mode` (real time / next pattern / song step) is
  only shown on the page; the sequencer does not use it (mutes act at once).
  Not mapped until MDT implements it.
- **Shift + MUTE:** all notes off (choke / panic).
- **Strips** (later): LEVEL = the 8 track volumes (through the track's
  instrument volume), Shift + LEVEL = pan, AUX = reverb send; in the Step view
  the APC drum fader modes (volume, pan, send, pitch / filter, envelope) on
  LEVEL / AUX / CONTROL / TUNE.

### 4.8 Browse (BROWSE held as a modifier, 2026-11-03)

BROWSE + a button opens a page for a sound; the Jam's view stays on the
pads (keep editing steps while the sound page is shown). Done:

| BROWSE + | page |
|---|---|
| SONG | load performance; Shift + BROWSE + SONG: save performance |
| a group button | the track's instrument page (selects the track; in the live sequencer the live track, as its track button) |
| a drum sample pad (Step rows 5..8, Pad view 4 x 4) | the drum page with that sample (`selectSample()`) |
| a step pad (drum pattern) | the step's sample, an empty step the active one |
| a piano roll / keyboard pad | the track's instrument |
| a pad in Scene / Arrange / Mute | the column's track instrument |
| a layer pad (Live views) | that live track's instrument |
| alone | the view's sound: Step drums the active sample, otherwise the selected (live) track's instrument, the Synth view the synth kits |
| alone, on the page it opened | back to the view's page (Pad view: the page before) |

On a page BROWSE opened (BROWSE lit) the encoder turns MDT's right encoder
(Shift: left), the encoder push is enter (Shift: back), e.g. voices,
performances, samples. The classic track's page comes from `seq.instrument`
(Dexed instance, MicroSynth, ePiano, Braids, MultiSample, Trio / Analog,
synth drums, granular, slices; external tracks: none); the live track's from
LiveSequencer's own `screen` / `screenSetupFn`, opened with
`UI_LiveSequencer::openScreen()` so it keeps the MIDI input. Loading a
performance is MDT's page (push: load, then its MIDI check).

Later modal uses: BROWSE + PAD MODE a kit (drum set) list, BROWSE + STEP
the pattern's type / instrument (gaps 1, 2), BROWSE + D-pad the browse
page's fields, BROWSE + REC sampling, BROWSE + a scene in the Synth view a
kit slot, BROWSE + SELECT + pad preview without opening.

### 4.9 STEP held: open a pattern (2026-11-03)

STEP is a modifier like BROWSE; alone it acts on the release (the Step view;
Shift + STEP the APC pattern editor; CLEAR + STEP clears at once). Done:

| STEP + | opens |
|---|---|
| a chain's pad (Scene: the chain row, Arrange: the cell's chain) | the Step view on the chain's first pattern, the column's track selected; the scene buttons show that chain's patterns (also when it is not at the focused song step); an empty chain: the track's pattern |
| a pad in Mute | that column's track pattern |
| a layer pad (Live, Live song) | the live sequencer's drum or melodic pattern editor (by the track's instrument) on that track and layer, opened as its EDITOR button does (it keeps the MIDI input) |
| a group button | the track's pattern in the Step view; in the live sequencer the track's editor on layer 1 (Shift + A..D: tracks 9..12) |

MDT: the drum and melodic pattern editors take the layer from the page's
parameter (`UI_LiveSequencer::openScreen(page, layer)`, 0 from the menu);
`_LCDML_DISP_cnt` fixed (it was one below the last menu id upstream, so the
melodic pattern editor could not be opened).

**Later: the live editors on the Jam (decided to plan, 2026-11-03).** With a
live sequencer editor open, the Jam navigates and edits it instead of the
layers view:
- The scene buttons are the bars (drum editor) or octaves (melodic editor)
  of the layer; one pad or button corresponds to a bar / octave.
- Zoom: pressing one pad zooms to that region (a bar's 16 steps, an
  octave's 12 notes on the pads); two pads zoom to the range between them;
  pressing the zoomed button again zooms out.
- The pads then edit the steps (drums: rows the drum slots, as the classic
  Step view; melodic: a piano roll), the D-pad scrolls, the group buttons
  pick the layer.
- Needs an interface to the editors' state (bar, layer, cell) instead of
  their touch-only statics.

## 5. Steps

Each step: MDT feature commit(s), `port/tests/host/jam.sim` rows with
`tools/jam_sim.py` (extend `jam state` with view, track, focus step,
modifiers), desktop test with the real Jam, `teensy-build.sh -f "-D
MASCHINE_JAM"` (no `APC` needed any more).

1. **Done (2026-10-30):** **Split driver and control:** `jam_control.cpp`, view table, modifiers,
   pinning, following page opens, native Arrange view (port of the APC song
   view and loop selection), Mute / Select / Group, transport extras
   (Shift + PLAY, tap, loop toggle, Shift + SONG, choke). D-pad and encoder
   leave `virtual_input`. The Jam stops depending on `APC`.
   Solo in MDT (sequencer and touch mute matrix) as its own feature commit.
   Left for later: Shift + MUTE (choke) needs an all-instruments panic in MDT;
   Shift + < (metronome) waits for the Live views.
2. **Done:** **`seq_ops.cpp`** (bug-fix-neutral refactor commit), queued song step jump,
   undo buffer, `ui_seq_data_changed()` (a function in UI.cpp that redraws the
   open page: the song page only redraws on its own events, so a flag would
   not be seen). The generator moves in step 4, with its first Jam use.
3. **Done:** **Scene view** with duplicate / clear of song steps and chains; arranger
   parts on the Arrange view's scene buttons.
4. **Done:** **Step view** (drum) with chain positions and follow, transposes,
   clear / duplicate; **piano roll** and GENERATE. Differences from §4.3/4.4:
   the view picks drums or piano roll by the pattern's content type (no
   Shift + STEP for it); Shift + STEP opens MDT's APC pattern editor (APC
   built) until the strip modes replace its fader modes; velocity pads cycle
   127 / 96 / 64 / 32; the piano roll is chromatic (C rows dim blue), D-pad
   up/down by 8 notes (Shift: 1); GENERATE runs the tracker's generator
   (`mdtracker_generate_next()`, next variant with the form's settings)
   instead of moving it to `seq_ops.cpp`.
5. **Done:** **Pad / keyboard view** through the input path; recording.
   Differences from §4.5: the keyboard is Maschine's (chromatic, 8 notes a
   row, C white; D-pad: an octave, Shift: a note), the drum pads start at
   the first sample played by a note (the pitched ones are not);
   `seq_track_output()` gives the selected track's channel and device:
   internal instruments through `handle_generic()` (source `MIDI_BY_JAM`),
   external outputs to `handleNoteOn()` directly. **Recording is the Jam's
   own** (REC while playing writes a pad's note at the nearest step of the
   pattern shown, also from the Step view's sample pads): MDT's live
   recording is switched off upstream (`seq_live_recording()` is not
   called), and `seq.recording` makes `handleNoteOn()` skip Dexed for the
   incoming note, so the Jam no longer sets it. Note Repeat: later.
6. **Done:** **Live views:** layers, record with count-in, merge / delete /
   clear, quantize; grid song. The Live views apply while the live
   sequencer has the input (its page): STEP shows the layers, SONG toggles
   layers / grid song, PAD MODE plays its active track (no channel needed:
   it takes all input). Differences from §4.6: layer actions work without
   REC (the touch screen wants REC and the active track); Shift + CLEAR
   clears CC and pitch bend together; Shift + scene 3 (quantize the layer
   now) is not mapped, the piano roll's layer selection is not reachable;
   the screen redraws through `LiveSequencer::notifyControllerChanged()`.
7. Later: strips modes, note repeat, mute snapshots (LOCK), save.

## 6. Song workflow walkthrough (2026-10-30, headless, jam_sim)

**The Jam leads** (decided after step 6): a view opens its page. SONG: the
live sequencer's loops, then the song's Scene and Arrange views (the loops
first if the screen does not show the view's page); Shift + SONG: the live
sequencer's song mode with the grid editor (grid song mode set); STEP: the
pattern editor; MUTE / SOLO pinned: the mute matrix. Screen pages still
switch the Jam's view (the Pad view stays).

**Live sequencer, default performance:** SONG → loops page; PAD MODE +
Shift + REC records track 1 (drums) from the pads with a count-in; group D
→ keyboard for track 4 (DX2), REC → layers; SONG → layers (mute etc.);
Shift + SONG → grid song: cells and the playback range show in the grid
editor on screen; PLAY plays it. Works.

**Classic sequencer, empty project (Clear ALL):** STEP → pattern 0: kick and
snare (one sample per step), pattern 1: hi-hats; SONG twice → Scene view:
track 1 → chain 0 (pattern 0), track 2 → chain 1 (pattern 1); DUPLICATE
scene 1 → 2, intro without hats; Arrange; PLAY at 240 BPM: 0, 1, 0, ...
Works.

**Missing / friction found:**
1. No new melodic pattern from the Jam: an empty pattern is a drum pattern
   (content type 0); the type is screen only. Idea: an empty pattern takes
   the selected track's type (or SELECT + STEP cycles DRM / INS / CHD).
2. Track types and instruments are screen only; after Clear ALL every
   classic track is DRM. Live sequencer tracks: device / instrument screen
   only.
3. Sounds and kits: no browsing from the Jam (voice select opens, no
   navigation); samples are found by scrolling the Step view's sample rows,
   without names.
4. Live sequencer REC: every loop pass with REC on records a layer, and the
   Jam shows no loop position; a take quickly fills the 4 layers. Idea: the
   loop's bar / beat on the scene buttons or the strips while recording;
   REC off at the loop's end.
5. SONG from the Step view goes through the live sequencer before the Scene
   view (two presses) - awkward in a classic-only session.
6. Scene view: an empty chain gets the pattern shown, so building a scene
   means STEP (choose a pattern), SONG, SONG, pad, for every track.
7. Live song mode "live record" (tape tracks, mute automation) is not
   reachable (Shift + SONG sets grid mode); pattern length in bars is screen
   only; Shift + SONG no longer toggles the classic song / pattern loop
   (`seq.play_mode` unmapped).
8. The APC fallback (Shift + STEP) misbehaves with the pattern editor page
   open (lazy velocity redraw, right buttons, pattern paging); STEP now
   always opens that page.
9. No mixing (strip modes), no save, no undo for live sequencer actions.

## 7. Decisions (2026-10-30)

- **D-pad and encoder:** as close to the Jam / Maschine as possible; no
  emulation of MDT's encoders and buttons for now (§4).
- **Follow the screen:** first yes; then (after step 6) the Jam leads: its
  views open their pages, the screen reflects the Jam (§6).
- **Empty chain slot in the Scene view:** gets the shown pattern, for quick
  variations (then DUPLICATE + pad for a copy to edit separately).
- **Song vs. pattern loop:** Shift + SONG (pinning is mode button + SONG).
- **Solo:** also on the touch mute matrix page (§4.7).

## 8. Open questions

- Without MDT navigation on the Jam, the screen needs its own encoders or
  touch for anything outside the Jam's views (the Jam was usable alone on the
  desktop before). BROWSE (§4.8) now gives the sound pages with the encoder;
  other pages still need the screen.
