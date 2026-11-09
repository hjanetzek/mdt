# MicroDexed-touch: bug fixes for upstream

Bugs found while porting MDT to the Raspberry Pi (Circle) and Linux that
also affect the Teensy builds. All checked against upstream `main` at
3c921db8 (2.0.5). Each fix is small; the diffs below are against 2.0.5.

The fixes are commits on top of upstream `main` (3c921db8), one per fix,
branch `upstream-fixes` in `hjanetzek/MicroDexed-touch`:

| # | commit |
|---|---|
| 1 | Song loop: restore the loop cases (start > end, end of range, end of song) |
| 2 | APC song mode: the song page draws the grid with apc(), not handleNoteOn(); 8 rows |
| 3 | UI.h: _LCDML_DISP_cnt is the last menu id (79 / 74) |
| 4 | Pattern editor preview, sequencer: msp[] only for the multisample instruments |
| 5 | check_internal_sd_card(): snprintf() at sd_string + 5 with the remaining size |
| 6 | Synth_Braids: update() read buffer[AUDIO_BLOCK_SAMPLES] |
| 7 | Portable code for all builds, not only MDT_CIRCLE (optional) |

Not compiled for the Teensy here; the touched files compile (syntax) with
the Linux port's flags without new errors.

## 1. Song loop: a loop range never jumps back (sequencer.cpp)

f573e30a replaced the loop cases in the song step advance with the
placeholder comment `// ... other loop cases remain unchanged ...`. Only the
single-step loop (`loop_start == loop_end`) is left. A loop range a..b never
jumps back at b, and `current_song_step` runs past `SONG_LENGTH`
(out-of-bounds reads of `seq.song`, `int8_t` overflow). The cases are the
ones still kept commented out further up in the same file (around line 221).

Fix: restore the cases (start > end, end of range, end of song) in place of
the placeholder. Commit: "Song loop: restore the loop cases (start > end,
end of range, end of song)" - applies to 2.0.5 as is.

## 2. APC song mode plays notes instead of lighting LEDs (UI.cpp, apc.cpp)

`print_chain_matrix_in_song_page()` draws the APC grid with
`handleNoteOn(11 / 6, note, colour, 1)`, which is MDT's note input: every
song page redraw in APC song mode plays notes on MIDI channels 6 and 11.
It and `apc_song()` also draw 16 rows on the 8-row grid; rows 8..15 wrap
to notes 120..127 (on the APC: other LEDs, Shift among them).

```diff
-                if (APC_MODE == APC_SONG)
+                if (APC_MODE == APC_SONG && y < 8) // the APC's grid LEDs (not notes to play), 8 rows
                 {
                   if (y == seq.cursor_scroll && x == seq.selected_track && ...)
-                    handleNoteOn(11, 64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 1);
+                    apc(64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 11);
                   else
-                    handleNoteOn(6, 64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 1);
+                    apc(64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 6);
```

The same change for the empty-step case (`handleNoteOn(11, ..., 5, 1)` /
`handleNoteOn(6, ..., 0, 1)` become `apc(..., 5, 11)` / `apc(..., 0, 6)`), and
in `apc.cpp`, `apc_song()`: `for (uint8_t y = 0; y < 16; y++)` becomes
`y < 8`. Commit: "APC song mode: the song page draws the grid with apc(),
not handleNoteOn(); 8 rows" - applies to 2.0.5 as is.

## 3. Menu count too low: pattern editors can't be opened (UI.h)

`_LCDML_DISP_cnt` must be the last `LCDML_add()` id. In 2.0.5 it is 77 /
73, but the last ids are 79 / 74. LCDMenuLib2 ignores elements above the
count, so jumps to them fail. With MUSIKANDMORE the drum and melodic
pattern editors (78, 79) can't be opened, without it the melodic one (74):
the live sequencer's EDITOR button on a melodic track does nothing. Found
because `OTHER_jumpToFunc(UI_func_melodic_pattern_editor)` returned to the
menu.

```diff
 #if defined MUSIKANDMORE
-  #define _LCDML_DISP_cnt 77
+  #define _LCDML_DISP_cnt 79 // the last LCDML_add() id
 #else
-  #define _LCDML_DISP_cnt 73
+  #define _LCDML_DISP_cnt 74 // the last LCDML_add() id
 #endif
```

(Our branch has more menu entries, so our commit says 82 / 77; the numbers
above are for 2.0.5.) It would help to keep this count next to the menu
list, or check it at compile time, since every new page shifts it.

## 4. Pattern editor preview: msp[] out of bounds for TRIO / ANALOG (ui_mdtracker.cpp)

`_mdt_preview_release_all()` and `_mdt_preview_step()` treat every
instrument 6..15 as a multisample player and use `msp[inst - 6]`. `msp` has
`NUM_MULTISAMPLES` (2) entries, so TRIO (8) and ANALOG (9), and the unused
slots up to 15, read past the array (and preview on a random channel). The
sequencer itself handles TRIO and ANALOG before this check; the preview
doesn't.

```diff
-    else if (inst > 5 && inst < 16) {
+    else if (inst > 5 && inst < 6 + NUM_MULTISAMPLES) {
       handleNoteOff(msp[inst - 6].midi_channel, n, 0, 0);
```

and the same in `_mdt_preview_step()` (`eff_inst`). For safety the same
bound in `process_instrument_track()` and `sendNoteOff()` in sequencer.cpp
(there TRIO / ANALOG are caught earlier, but slots 10..15 still read past
`msp`). Commit: "Sequencer, pattern editor preview: msp[] only for the
multisample instruments" (ours also covers our extra instrument 10).

## 5. check_internal_sd_card(): snprintf size (MicroDexed-touch.ino)

`snprintf_P(sd_string + 5, sizeof(sd_string), ...)` writes at offset 5 but
passes the whole buffer's size, so it can write 5 bytes past the end.
Found by Android's FORTIFY. 2.0.5 has the fix only in the `MDT_CIRCLE`
branch; the Teensy branch still has the bug.

```diff
-snprintf_P(sd_string + 5, sizeof(sd_string), PSTR("FAT %2d %02dGB"), volume_internal.fatType(), int(volumesize));
+snprintf_P(sd_string + 5, sizeof(sd_string) - 5, PSTR("FAT %2d %02dGB"), volume_internal.fatType(), int(volumesize));
```

(Then the `#ifdef MDT_CIRCLE` around it can go.) Commit:
"check_internal_sd_card(): snprintf() at sd_string + 5 with the remaining
size".

## 6. Braids: reads one sample past the buffer (third-party/Synth_Braids/synth_braids.cpp)

`AudioSynthBraids::update()` reads `buffer[buffer_index + 1]` when
`buffer_index + 1 == AUDIO_BLOCK_SAMPLES`, i.e. `buffer[128]`. Undefined
behaviour; GCC 15 used it to drop the loop entirely.

```diff
-        if(buffer_index+1 > AUDIO_BLOCK_SAMPLES){
+        if(buffer_index+1 >= AUDIO_BLOCK_SAMPLES){
           val2 = 0;
```

Part of our initial port commit ("Circle port: MicroDexed-touch builds and
runs headless").

## Optional: portability, harmless on the Teensy

These are already in 2.0.5, but only behind `#ifdef MDT_CIRCLE`. They are
correct on the Teensy too, so the `#ifdef`s could go:
- pointer casts through `uintptr_t` (granular.cpp, system_tests.cpp);
- `const char*` results of `strrchr()` / `strstr()` (UI.cpp `basename()`,
  voice_categories.cpp);
- the `EditableValue` templates: instantiate them in editableValue.cpp,
  with `extern template` in the header. The header's explicit
  instantiations come before the member definitions, so clang emits no
  members (GCC only gets away with it by instantiating in every
  translation unit);
- `ui_screensaver_running()`.
