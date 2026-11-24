# LXR patterns as MDT performances

**MDT 2.0.13 (unified sequencer, 2026-11-24):** the converter still writes the classic sequencer's files (`patterns.json`, `chain.json`, `song.json`, ...), which 2.0.13 does not read: its performances load the kit (`lxrdrums.json`, the LXR Drums' file since the rename) and the tempo, no patterns. The sequencer part needs rewriting for the unified sequencer's project (`useq.txt`: drum tracks with the drum table's "LXR 1".."LXR 6 B", notes 108..114); the demo performances are regenerated after that.

`tools/lxr2mdt.py` converts an LXR project folder (OpenElixir-02 or the stock firmware: its patterns, songs and kits) into an MDT performance that plays the patterns on the synthesized drums (`LXR_DRUMS`). This file describes both formats, the mapping, and what MDT has no place for yet, with a way to add each.

```sh
P="../tmp/lxr/Hrtl_LXR-02_DLC/Hrtl LXR-02 DLC/ProjectFiles/DLCprjct (w demo patterns)"
tools/lxr2mdt.py "$P" --pattern 0 --perf 50 --image host/sd.img      # one pattern
tools/lxr2mdt.py "$P" --pattern 0 1 2 3 --perf 51 --pi               # four, one after the other
tools/lxr2mdt.py PROJDIR --song 5 --perf 52 --out DIR                # a song (its pattern list)
tools/lxr2mdt.py "$P" --pattern 0 --perf 50 -v                       # each step that isn't converted
tools/lxr2mdt.py PROJDIR... --fill 0 99 --pi                         # whole collections: all slots
```

`--fill FIRST LAST` makes performances FIRST..LAST from all non-empty patterns of the projects given (a pattern that is in several projects once): first each pattern alone, with its own kit ("DLCprj 07": the project name cut to 6 characters, as the load page shows about 11), then each project's patterns in order, as many per performance as fit ("DLCprj 07-10", the first pattern's kit). Installed on the Pi (2026-11-03): the factory projects PROJ01-05, HRTL UNTZ and the DLC demo project gave 77 single patterns and 20 combined ones, performances 0-96 (about 50 KB each, 30 files; 5 minutes over TFTP).

The performance is a copy of a template (`--template DIR`, default `MicroDexed-touch/addon/SD/PERFORMANCE/0`). The converter replaces the sequencer's files and the kit: `patterns.json`, `velocity.json`, `fx_inst/fx_cmd/fx_val.json` (empty), `chain.json`, `transp.json`, `song.json`, `sequencer.json` (tempo, track and pattern types, chance, name) and `synthdrums.json`. The template's instruments, effects and mixer stay. Load it with Load/Save > Load Perf.

Checked (2026-11-03): the DLC demo pattern 0 converted to performance 50 on the desktop build and played for 2 loops gave 25/66/64/16/33/81 triggers on voices 1-6 (expected from the pattern: 24/64/62/16/32/78; start and stop by hand). The songs in the collections at hand (`tmp/lxr`) are all empty; a song written for the test (patterns 0, 1, 0, loop) gave 3 positions sharing the chains of pattern 0.

## The LXR's format (OpenElixir-02 `presetManager.c`, `sequencer.h`)

A project folder (`PROJxx`) holds up to 64 of each, named `NN-NAME.EXT` (NN 00-63):
- `NN-NAME.SND`: a kit. 8 byte name, the 247 sound parameters (`PAR_*`), OpenElixir-02's engine block (`"OE02"`, 6, the engines of the 6 slots).
- `NN-NAME.PAT`: a pattern.
  - 8 byte name, then the version tag `PatV02` / `PatV03` (V1 has none).
  - Per track (7): 64 steps of 7 bytes: volume (bit 7 active, bits 0-6 velocity), probability (0-100), note (60 = the voice's own pitch, `SEQ_DEFAULT_NOTE`), two parameter locks (number, value; 255 = none). V3 adds 64 timing bytes per track: flam (low nibble: off, x2, x3, x4, x6, x8) and shift (high nibble: 0-14, 7 = none).
  - The main steps: per track 4 bars × 16 bits (a set bit plays the step).
  - Shuffle (1 byte), the track lengths (7 bytes, 1-64), the kit number (V2 and up).
  - Sizes: V1 3208 bytes, V2 3215, V3 3663.
- `NN-NAME.SNG`: a song. 8 byte name, 64 pattern numbers (64 = end, 65 = loop).
- `GLO.CFG`: the global settings from `PAR_BEGINNING_OF_GLOBALS` on; the first byte is the tempo (`PAR_BPM`).
- `PRJ.NFO`: the project name. `TMP/TMP.PAT`: the pattern being edited, without a name.

The step note shifts the voice's oscillators by `note - 60` semitones (`osc_setBaseNote()`). A lock sets a parameter for its step: the number is the parameter in the LXR's MIDI numbering (as `midiParser_ccHandler()` takes it: up to 127 a CC, above an NRPN), and the parameter returns to its kit value when the next step sets a lock on that track (`autoNode_setDestination()`).

## MDT's format (`sequencer.h`, `dexed_sd.cpp`)

A performance is a folder `/PERFORMANCE/N` (0-99) of JSON files. The step sequencer:
- 32 patterns of 16 steps (`seq.note_data`, `seq.vel`): one note per step. A drum pattern's note is the drum table's note (the synthesized drums: "Synth 1".."Synth 6", "Synth 6 B", notes 108-114), its velocity 1-127 (above 209: a pitched sample).
- Per pattern: content type (0 drums), chance (0-100, applied to each step), velocity variation.
- Per step one effect (`fx_inst`, `fx_cmd`, `fx_val`: the tracker's commands: reverb, delay, pan, volume, transpose, gate, hold, arpeggiator, Dexed voice).
- 32 chains of up to 16 patterns, a transpose per chain entry.
- The song: 8 tracks × 64 positions, a chain per track and position (99: none). A position lasts as long as its longest chain; shorter chains repeat.
- `sequencer.json`: tempo (`seq_bpm`, `seq_tempo_ms` = 60000000 / BPM / 4), track types (0 drums), the name (`seq_name`).

## The mapping

| LXR | MDT |
|---|---|
| track 1-7 | drum track 1-7, playing "Synth 1".."Synth 6 B" (notes 108-114); track 8 empty |
| pattern (up to 4 bars) | a song position: per track a chain, one MDT pattern per bar (identical bars share one) |
| step volume | step velocity |
| step probability | the MDT pattern's chance, if all steps of the bar have the same one |
| track length | unrolled to the pattern's bars (the longest track, rounded up to 16 steps) |
| `--pattern` list / song | the song positions |
| the first pattern's kit (`--kit`) | `synthdrums.json` (parameters, engines, name) |
| tempo (`GLO.CFG`) | `seq_bpm`, `seq_tempo_ms` |
| pattern / song name | the performance name ("LXR NAME") |

Limits: MDT's 32 patterns and 32 chains per performance hold about 4-5 LXR patterns (the factory project PROJ04's patterns 0-3: 25 patterns, 26 chains); the converter stops with the counts when they don't fit.

## Not converted, and how it could be

The converter counts each of these (`-v`: each step). Ordered by how audible it is.

1. **Step notes.** MDT's drum steps play the voices at note 60. The factory projects store note 63 on almost every step (also HRTL's), so their patterns play 3 semitones higher on the LXR than in MDT; about 9 % of all steps have their own note.
   - Per track (covers the constant 63): a base note per voice in `synthdrums.json`, used by the drum table's triggers (`lxr_drums_note_on()` passes it to `noteOn()`). The converter writes the track's most common note.
   - Per step: a tracker command "note" (`fx_cmd`, `fx_val` = the note) that the drum track applies to a synthesized drum's trigger (the transpose command `MDT_FX_TRN` could do it relative to 60). The pitched-sample coding (velocity 210 + sample) can't address the synth entries (90-96: above 255).
2. **Parameter locks** (two per step). MDT has no step automation for the synthesized drums.
   - A tracker command "LXR parameter": `fx_inst` the parameter, `fx_val` the value; the sequencer sets it before the trigger (`lxr_drums.setParameter()`) and returns the parameter to its kit value at the track's next step, as the LXR's automation nodes do. MDT has one command per step, so the second lock needs a second command column or is dropped.
3. **Kits of further patterns.** An LXR pattern selects its kit; a performance has one.
   - A kit per song position: the converter installs the project's kits as a bank (`tools/synthkits.py`) and writes a position-to-kit list into `synthdrums.json`; the sequencer loads the kit when the position starts (247 parameters through the parameter setter: well below a millisecond), or a tracker command "kit".
4. **Step probabilities** that differ within a bar (MDT's chance is per pattern).
   - A tracker command "chance" (`fx_val` 0-100) that `check_probability()` uses for its step.
5. **Flams** (2-8 hits within a step) and **shift** (-7..+7 eighths of a step).
   - Tracker commands "retrigger" (the count; the sequencer's ticks per step place the hits) and "delay" (ticks after the step's start).
6. **Polymeter** (differing track lengths). MDT's tracks restart with the song position, so a 7-step track repeats within the pattern's bars and restarts with them instead of drifting against the others (the LXR with bar reset off).
   - Unroll to the least common multiple (up to 16 patterns per chain: 256 steps; uses many of the 32 patterns), or a length per MDT pattern (the global `pattern_len_dec` per pattern or track).
7. **Shuffle.** MDT has no swing.
   - A swing setting in the sequencer (delay every second 16th by a part of a step, as the LXR's `seq_shuffleTable`), saved in `sequencer.json`.
8. **More patterns** than one performance holds.
   - Split into several performances (a `--split` that fills performance N, N+1, ...), or larger pattern tables on the Pi (the limits are compile-time constants; the Teensy has no RAM for more).
9. Also not taken: the song's loop flag (MDT's song starts again at its end), the other globals in `GLO.CFG` (bar reset mode, MIDI settings), the LXR's mutes and Euclid generator settings.
