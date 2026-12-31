# LXR patterns as MDT performances

`tools/lxr2mdt.py` converts an LXR project folder (OpenElixir-02 or the stock firmware: its patterns, songs and kits) into an MDT performance of MDT 2.0.13's unified sequencer that plays the patterns on the LXR Drums (`LXR_DRUMS`). This file describes both formats, the mapping, and what MDT has no place for yet, with a way to add each.

```sh
P="../tmp/lxr/Hrtl_LXR-02_DLC/Hrtl LXR-02 DLC/ProjectFiles/DLCprjct (w demo patterns)"
tools/lxr2mdt.py "$P" --pattern 0 --perf 50 --sd host/sd            # one pattern
tools/lxr2mdt.py "$P" --pattern 0 1 2 3 --perf 51 --pi               # four, one after the other (song rows)
tools/lxr2mdt.py PROJDIR --song 5 --perf 52 --out DIR                # a song (its pattern list)
tools/lxr2mdt.py "$P" --pattern 7 8 9 10 --name "DLCprj 07-10" --perf 95 --pi   # own name
tools/lxr2mdt.py "$P" --pattern 0 --perf 50 -v                       # each step that isn't converted
tools/lxr2mdt.py PROJDIR... --fill 0 99 --pi                         # whole collections: all slots
tools/lxr2mdt.py PROJDIR... --fill 0 99 --only 60 69 --pi            # of these only slots 60..69
```

`--fill FIRST LAST` makes performances FIRST..LAST from all non-empty patterns of the projects given (a pattern that is in several projects once): first each pattern alone, with its own kit ("DLCprj 07": the project name cut to 6 characters, as the load page shows about 11), then each project's patterns in order, as many per performance as fit ("DLCprj 00-15", the first pattern's kit). `--only A B` converts and installs only the performances A..B of that numbering.

The performance is a copy of a template (`--template DIR`, default `MicroDexed-touch/addon/SD/PERFORMANCE/0`) without the old sequencers' files (below); the converter writes `useq.txt` (the sequencer), `sequencer.json` (name, MIDI channels) and `lxrdrums.json` (the kit). The template's instruments, effects and mixer stay. Installing (`--sd`, `--image`, `--pi`) removes the old sequencers' files, `synthdrums.json` and the project backups (`useq1..5.bak`) from the slot first: otherwise a performance there before would stay importable (IMPORT OLD SEQUENCERS, PREVIOUS SAVE). Load it with Load/Save > Load Perf.

History: up to MDT 2.0.5 the converter wrote the classic sequencer's files (`patterns.json`, `velocity.json`, `fx_*.json`, `chain.json`, `transp.json`, `song.json`, `sequencer.json` with tempo and track types) and the kit as `synthdrums.json`. MDT 2.0.13 still plays such performances: without a `useq.txt` it imports the old sequencers' data when loading (`useq_performance_load()`, `useq_import_old()`), and since MDT `a2f17702` it loads `synthdrums.json` when there is no `lxrdrums.json` (before, all of them played the init kit). The converter writes the native format since 2026-11-25.

Installed on the Pi (2026-11-03, old format): the factory projects PROJ01-05, HRTL UNTZ and the DLC demo project gave 77 single patterns and 20 combined ones, performances 0-96 (`--fill 0 99 --pi`). Regenerated in the native format (2026-11-25): slots 90..96 (see "Checked"); 0..89 are still the old format (they play, see above).

Checked (2026-11-25, desktop headless build, control port 5120): the performances of slots 90..96 (the DLC demo project, made as the 2026-11-03 fill placed them: `--pattern 14 --name "DLCprj 14"` for 90, ... `--pattern 11 12 13 14 --name "DLCprj 11-14"` for 96) each loaded through Load Perf. with their kit (Goondam, Express, Lambo, Faders, Zipper, Dropbar, Mist); played once through with the Jam's PLAY, the LXR engine's triggers per voice matched the notes of `useq.txt` (between the notes without and with a chance; a few more where the stop came after the next pass's first step); saved again by MDT, the tracks, rows, chains, patterns and notes of its `useq.txt` were identical to the converter's. On the Pi the same seven loaded with their kits. The songs in the collections at hand (`tmp/lxr`) are all empty.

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

## MDT's format (2.0.13: `sequencer/unified_seq_io.cpp`, `unified_seq_types.h`, `dexed_sd.cpp`)

A performance is a folder `/PERFORMANCE/N` (0-99). The unified sequencer keeps its project in `useq.txt`, one record per line (written by `useq_write()`, read by `useq_load_file()`; what a file leaves out keeps the defaults of an empty project):
- `USEQ 2`, `SAVENO n` (the saves of the project), `BPM` (tenths), `CLOCK`, `LOOP start end` (255: no loop range; the song repeats from row 0 at its end), `ARRANGER` (song parts on / off) and further song settings (`TAPEINS`, `GRID`, `ZONES`, `PART`, `LIVELEN`).
- `TRACK n mode device instrument channel quantize velocity swing transpose layerMute flags harmonize` + the arpeggiator's 15 fields + `chordVoices`: 24 tracks, 1-12 SONG tracks (mode 0: they play chains in song rows), 13-24 LIVE tracks. Instrument 0 (`USEQ_INS_DRUM`) plays the drum table, 67 (`USEQ_INS_LXRDRUMS`, "LXR NOTE") the LXR Drums' note voice chromatically.
- `ROW r c1 .. c24`: song row r, per track a chain (255: none). A row lasts as long as its longest chain; shorter chains repeat within it. An empty row ends the song (it starts again at row 0).
- `CHAIN c n` + n slots `pattern transpose layerMask repeat`.
- `PAT p length view chance velVar colour flags`: patterns 0-99 (the SONG patterns) of 1-128 steps (view 0: drum hits; chance: the pattern's trigger probability), followed by its notes `N step tick note velocity length flags aux` (24 ticks per step; a drum hit's note is the drum table's note, the LXR Drums' "LXR 1".."LXR 6 B" 108-114; kind NOTE: aux = the note's chance in percent, 0 = always) and step FX `F step slot cmd value target flags` (the tracker's commands).
- `END`.

`sequencer.json` (2.0.13 saves only these): the name (`seq_name`, 24 characters), the MIDI channels (`drum_midi_channel`, `slices_midi_channel`, `synth_drums_midi_channel`, `lxr_drums_midi_channel` and `lxr_note_midi_channel` for LXR DRUMS / LXR NOTE; 17 off; a channel left out keeps the previous performance's), the sample voice groups. `lxrdrums.json`: the LXR Drums' kit (`name`, the 247 sound parameters `kit`, `engines`, `note_voice`, morph kit and amount, sends, `volume` LO / HI, `level`, `split`, `fx_mix`).

## The mapping

| LXR | MDT |
|---|---|
| track 1-7 | SONG track 1-7: instrument DRUM, playing "LXR 1".."LXR 6 B" (notes 108-114); the other tracks as in an empty project |
| pattern (up to 64 steps) | a song row: per track a chain of one pattern (identical patterns of the performance shared; chain n plays pattern n) |
| track length | unrolled to the pattern's bars (the longest track, rounded up to 16 steps): the pattern's length; all tracks of a row are equally long, so the row lasts as long as the LXR pattern |
| a silent pattern | an empty pattern on track 1 that keeps its time (an empty row would end the song) |
| step volume | the note's velocity (1-127) |
| step probability (percent) | the note's chance (aux; 100 and above, and 0 (only in garbage data seen): always) |
| `--pattern` list / song | the song rows, in order; at the end the song repeats (LXR song end and loop alike) |
| the first pattern's kit (`--kit`) | `lxrdrums.json` (parameters, engines, name; level 100, no sends) |
| tempo (`GLO.CFG`) | `BPM` in `useq.txt` |
| pattern / song / project name, `--name` | `seq_name` ("LXR NAME"; `--name` as given) |
| - | `lxr_drums_midi_channel`, `lxr_note_midi_channel`: 17 (off, MDT's default; the sequencer needs no channel) |

LXR NOTE (instrument 67, 200 since 2026-12-31; the converter writes `INSTIDS 2`) is not used: it plays one voice (the kit's `note_voice`) chromatically, and the converter has no use for it (the LXR's step notes would need a pitch per voice, see below). The old converter (2.0.1) had no use for its predecessor instrument 10 either.

Limits: 100 patterns per performance (a 4 bar LXR pattern needs at most 7), 255 song rows (LXR songs have up to 64 positions). The whole DLC demo project (16 patterns) fits into one performance (100 patterns); the converter stops with the count when it doesn't fit.

## Not converted, and how it could be

The converter counts each of these (`-v`: each step). Ordered by how audible it is.

1. **Step notes.** MDT's drum hits play the voices at note 60. The factory projects store note 63 on almost every step (also HRTL's and the DLC project's), so their patterns play 3 semitones higher on the LXR than in MDT; about 9 % of all steps have their own note.
   - Per step: the unified sequencer's pitched drum notes (kind 2, `USEQ_KIND_PITCHED_DRUM`: note = the pitch, aux = the drum table entry; the LXR entries 90-96 fit, unlike the old sequencer's velocity coding): the drum output would pass the pitch to the LXR voice's trigger (`noteOn()` with the note), the converter writes them for the steps whose note isn't 60.
   - Per track (covers the constant 63): a base note per voice in `lxrdrums.json`, used by the drum table's triggers.
2. **Parameter locks** (two per step). MDT has no step automation for the LXR Drums.
   - A step FX command "LXR parameter" (a new `UseqFxCmd`: up to 8 FX per step, so both locks fit; the parameter number needs a field: `target` or two commands) that sets the parameter before the step's notes and returns it to its kit value at the track's next step, as the LXR's automation nodes do. Or CC notes (kind 3) on a track routed to the LXR DRUMS MIDI channel, which takes the LXR's CC / NRPN map (no return to the kit value).
3. **Kits of further patterns.** An LXR pattern selects its kit; a performance has one.
   - A kit per song row: the converter installs the project's kits as a bank (`tools/lxrkits.py`) and puts a step FX "kit" on the row's first step; the sequencer loads the kit (247 parameters through the parameter setter: well below a millisecond).
4. **Flams** (2-8 hits within a step) and **shift** (-7..+7 eighths of a step). None in the collections at hand (`tmp/lxr`).
   - Notes at ticks (24 per step): a shift is the note's tick (a negative one: the step before), a flam several notes within the step. The LXR's exact flam timing and velocities are to be taken from OpenElixir-02's sequencer first.
5. **Polymeter** (differing track lengths). The converter unrolls each track to the LXR pattern's bars, so a 7-step track restarts with the pattern instead of drifting against the others (the LXR with bar reset off).
   - A pattern of the track's own length repeats by itself within the row (a row lasts as long as its longest chain) but restarts with the next row; unrolling to the least common multiple (up to 128 steps per pattern) would drift as the LXR, but changes the row's length.
6. **Shuffle** (3 patterns of the collections).
   - The tracks' swing (`TRACK` field, -50..+50 %), after comparing it with the LXR's `seq_shuffleTable`.
7. Also not taken: the LXR song's end (MDT's song repeats, as with the loop flag), the other globals in `GLO.CFG` (bar reset mode, MIDI settings), the LXR's mutes and Euclid generator settings.

Done since the old converter: step probabilities per step (the notes' chance), patterns longer than a bar (one pattern per track and LXR pattern), 100 patterns per performance (about 14 four-bar LXR patterns instead of 4-5).
