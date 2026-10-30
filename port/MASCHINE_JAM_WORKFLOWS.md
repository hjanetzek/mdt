# Maschine Jam: workflows (from NI's manual)

What the Jam does with the Maschine software, as a reference for MDT's own Jam
control. Source: *MASCHINE JAM Manual* (English, 2016-09-30), chapters 3–8;
page numbers in brackets. Summarised in our own words; the browser, plug-in
mode, Smart Strip plug-in control and troubleshooting chapters are left out.
The proposal for MDT is in `MASCHINE_JAM_WORKFLOW_PLAN.md`.

## 1. Maschine terms

| Maschine | Meaning |
|---|---|
| Group A–H | A kit or instrument rack: 16 Sounds, its own Patterns and insert FX. One Group button per group, below the pads. |
| Sound 1–16 | One instrument or sample slot in a group; pads labelled 1–16 (the bottom-right 4×4 block). |
| Pattern | A sequence for one group (up to 256 bars). A group has several patterns. |
| Scene | One pattern per group, played together (intro, verse, ...). Scene buttons 1–8 above the pads, Shift + scene for further banks. |
| Song | Scenes in order; a loop range can repeat some of them. |
| Step Grid | The step size (1/4 .. 1/32): step-mode resolution and quantize. Also: Nudge, Arrange and Perform grid (scene switch quantize). |
| Lock | Up to 64 snapshots of all parameters, mute and solo included; recall or morph. |

## 2. Controls and Shift functions [29–37]

```
 SONG(PIN)   1     2     3     4      5     6     7     8        LEVEL meters
 STEP        UNDO  REDO  QUANT Q50%   SEM-  SEM+  OCT-  OCT+     MST GRP IN1 CUE
 (PIANO ROLL)                                                    (IN2)
 PAD MODE                 8 x 8 click pads                         Encoder
 (KEYBOARD)               (pads 1-16 = bottom right 4x4)           (touch, push)
 CLEAR (CLR AUTO)
 DUPLICATE (DOUBLE)       A     B     C     D     E     F     G     H   BROWSE
 D-pad                    (A = FOLLOW, E VARIATION, F TS EDIT, G SAVE, H INSTANCE)
 NOTE REPEAT (ARP)
 MACRO LEVEL AUX CONTROL AUTO    8 Smart Strips    PERFORM(FX SELECT) NOTES LOCK TUNE SWING
 SHIFT  PLAY  REC       <      >     TEMPO  GRID       SOLO      MUTE     SELECT
       (RESTART)(COUNT-IN)(METRO)(LOOP)(TAP)(REC MODE)(PAT LENGTH)(CHOKE)(ACCENT)
```

- **Temporary modes** stay active while their button is held: SELECT, SOLO,
  MUTE, DUPLICATE, CLEAR. **Pin:** hold the mode button and press SONG; it then
  stays until pressed again. Once pinned, it pins itself the next time too [41].
- **Permanent modes** toggle: BROWSE, SONG, STEP, PAD MODE, the strip modes.
- **Shift + encoder** turns in finer steps. Shift + UNDO / REDO: step undo [43].
- The **D-pad** moves through the overlay, group banks, pattern rows and
  keyboard octaves; the encoder confirms.
- The pads report only on / off (one bit per pad in input report 1, see
  `maschine_jam.cpp`). Step input uses a default and an accent velocity
  (Shift + SELECT = ACCENT), set in REC MODE [70].

## 3. Workflows

### 3.1 Recording setup [64–71]

- **Tempo:** hold TEMPO, turn the encoder. **Tap tempo:** Shift + TEMPO in time.
- **Step grid:** hold GRID and press scene 1–4 (1/4, 1/8, 1/16, 1/32), or GRID +
  encoder through STEP / NUDGE / ARRANGE / PERFORM.
- **Pattern length:** in SONG view select a pattern, Shift + SOLO (PAT LENGTH),
  press a pad per bar (one pad = one bar), SONG to leave.
- **Record mode:** Shift + GRID: metronome (level, division, auto-on with
  record), count-in length (1/2/4 bars), input quantize (none / on record /
  on play and record), default and accent velocity, pattern follow.

### 3.2 Beats in real time: Pad mode [72–76]

1. A group button selects the group (kit); PAD MODE lights pads 1–16.
2. Play the pads. **REC** while playing records (Shift + REC: with count-in).
3. **Note Repeat:** hold NOTE REPEAT, hold pads: they repeat at the rate set
   on the overlay (rate, triplet/dotted, gate, lock, hold/latch). Works with
   the transport stopped (own clock).
4. **Choke:** Shift + MUTE stops every sounding voice (panic).

### 3.3 Beats in Step mode [76–79]

1. Select a group, create or select a pattern in SONG view, press STEP.
2. Hold STEP + scene 1 / 4 / 8: sequence 1, 4 or 8 sounds at once (1 sound on
   2–4 lanes, 4 sounds on 2 lanes each, 8 sounds on one lane each).
3. SELECT + pad 1–16 picks the sound without playing it.
4. Press pads to set steps, again to remove them. Shift + SELECT (ACCENT)
   toggles accent input (brighter pads).
5. PLAY: a running light shows the playhead; editing continues while playing.
6. Patterns longer than the grid: scene buttons 1–8 select the part shown;
   **Shift + A (FOLLOW)** makes the view follow the playhead.
7. STEP again leaves step mode.

### 3.4 Melodies: Keyboard and Piano Roll [82–99]

- **Keyboard:** Shift + PAD MODE. The 64 pads play the focused sound at
  different pitches, root notes white; D-pad up/down shifts octave. REC + PLAY
  records.
- **Scale / chord:** touch the encoder for the scale overlay: root, scale type,
  chord mode (off, harmonizer intervals 1-3, 1-5, 1-3-5, ..., chord sets Maj/Min
  1–8). Pads show scale tones; a chord plays from one pad.
- **Arpeggiator:** Shift + NOTE REPEAT (ARP): keyboard mode with the arp (type
  up/down/up&down/order played/chord, rate, sequence, octaves, gate, dynamic,
  lock, hold).
- **Piano Roll:** in SONG view select a group and pattern, Shift + STEP. X = time,
  Y = pitch (in scale). SELECT + pad 1–16 picks the sound; pads toggle notes;
  ACCENT; scene buttons and FOLLOW as in step mode.
- **Notes mode** (NOTES + 1/2/3): each Smart Strip strums a chord (Guitar,
  Chords, User); the pads show and edit the chord notes.

### 3.5 Editing patterns [100–112]

| Action | Buttons |
|---|---|
| Quantize / half quantize | Shift + QUANT / QUANT 50% (scene 3 / 4) |
| Double the pattern (length and content) | SONG view, select pattern, Shift + DUPLICATE |
| Transpose (selection or whole pattern) | Shift + SEM- / SEM+ / OCT- / OCT+ (scene 5–8) |
| Nudge grid | GRID + encoder: NUDGE |
| Variation (random / humanize a sound) | SELECT + sound, Shift + E (VARIATION), encoder, Apply |
| Clear a group / a sound | hold CLEAR + group button / (Pad mode) CLEAR + pad 1–16 |
| Clear modulation of the sound | Shift + CLEAR (CLR AUTO) |
| Duplicate a group / a sound | hold DUPLICATE + source, then targets (several in a row) |
| Clear a pattern | SONG view, hold CLEAR + its pad |
| Duplicate a pattern | SONG view, hold DUPLICATE + source pad, target pads |
| Save the project | Shift + G (SAVE) |

DUPLICATE and CLEAR can be pinned (+ SONG).

### 3.6 Arranging: SONG (Project) view [113–120]

- **Layout:** each column = one group (group button below); the pads above are
  its patterns (up to 8, D-pad up/down for more). Bright = the pattern this
  scene plays, half-lit = other existing patterns, unlit = empty.
- **Create a scene:** press a scene button (a new one is white), press one pad
  per group column to choose its pattern; a pad in an unlit slot creates a
  new pattern. PLAY plays the scene.
- **Trigger scenes:** press scene buttons while playing; the switch waits for
  the Perform grid. Shift + scene: other scene banks.
- **Loop:** Shift + > (LOOP), press the start and end scene; the scenes in
  between light up; PLAY loops them; Shift + > again ends the loop. Or hold a
  scene button and turn the encoder.
- **Duplicate a scene:** hold DUPLICATE, press the source scene, then targets.
- **Clear a scene:** hold CLEAR + scene (its patterns remain).
- **Perform grid:** GRID + encoder: PERFORM sets the scene switch quantize.

### 3.7 Mixing and performing [121–147]

- **Level mode:** LEVEL + group: the strips are the 8 group volumes; group +
  pad: 8 sound volumes (< > for sounds 9–16). Shift + LEVEL: pan. AUX: sends.
  TUNE, SWING, CONTROL (plug-in parameters with < >), MACRO likewise.
- **Solo:** hold SOLO + group or pad (again: off). Soloed bright, others dim.
- **Mute:** hold MUTE + groups or pads. Muted half-lit, audible full.
  Pin either with + SONG.
- **Perform FX:** PERFORM, a strip per group (filter, flanger, burst echo,
  stutter, ...); Shift + PERFORM + encoder selects the effect.
- **Automation:** hold AUTO and move strips while playing: records modulation.
- **Lock:** LOCK stores a snapshot (mute/solo included); Shift + LOCK shows
  snapshots on the pads: press to focus / recall, LOCK to update, CLEAR + pad
  to delete, morph over a time or to the grid.
- **Level meters:** MST, GRP, IN1/IN2, CUE choose what the meters show; the
  encoder then sets that level.
- **Transport:** PLAY, Shift + PLAY = restart from the loop start; REC, Shift +
  REC = count-in; Shift + < = metronome; footswitch: play / record.
