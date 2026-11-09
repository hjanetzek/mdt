# Bug fixes from the Raspberry Pi / Linux port

These are bugs I found while porting MicroDexed-touch to the Raspberry Pi
(Circle) and Linux. They also affect the Teensy builds. The fixes are based
on `main` at 3c921db8 (2.0.5), one commit per fix:

| # | commit | fix |
|---|---|---|
| 1 | c1912391 | Song loop: restore the loop cases (start > end, end of range, end of song) |
| 2 | ee3dfb84 | APC song mode: the song page draws the grid with apc(), not handleNoteOn(); 8 rows |
| 3 | c7e509b7 | UI.h: _LCDML_DISP_cnt is the last menu id (79 / 74) |
| 4 | d293b848 | Pattern editor preview, sequencer: msp[] only for the multisample instruments |
| 5 | ff967e7c | check_internal_sd_card(): snprintf() at sd_string + 5 with the remaining size |
| 6 | 62864aaa | Synth_Braids: update() read buffer[AUDIO_BLOCK_SAMPLES] |
| 7 | 2094cfac | Portable code for all builds, not only MDT_CIRCLE (optional) |

Commit 7 is optional; the others are independent of each other and can be
picked one by one.

Testing: the fixes run in the Pi and Linux builds of the port. This branch
itself has not been compiled for the Teensy: please give it a build. The
changed files pass a syntax check with the Linux compiler and add no new
errors.

## 1. Song loop: a loop range never jumps back (sequencer.cpp)

f573e30a replaced the loop cases in the song step advance with the
placeholder comment `// ... other loop cases remain unchanged ...`. Only the
single-step loop (`loop_start == loop_end`) is left. A loop range a..b
therefore never jumps back at b, and `current_song_step` runs past
`SONG_LENGTH` (out-of-bounds reads of `seq.song`, `int8_t` overflow).

The fix restores the cases (start > end, end of range, end of song) in place
of the placeholder. They are the ones still kept commented out further up in
the same file (around line 221).

## 2. APC song mode plays notes instead of lighting LEDs (UI.cpp, apc.cpp)

`print_chain_matrix_in_song_page()` draws the APC grid with
`handleNoteOn(11 / 6, note, colour, 1)`, which is MDT's note input: every
song page redraw in APC song mode plays notes on MIDI channels 6 and 11.
It and `apc_song()` also draw 16 rows on the 8-row grid, so rows 8..15 wrap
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

The empty-step case gets the same change, and `apc_song()` in `apc.cpp`
loops over 8 rows instead of 16.

## 3. Menu count too low: pattern editors can't be opened (UI.h)

`_LCDML_DISP_cnt` must be the last `LCDML_add()` id. In 2.0.5 it is 77 / 73,
but the last ids are 79 / 74. LCDMenuLib2 ignores elements above the count,
so jumps to them return to the menu:
- with MUSIKANDMORE, the drum and melodic pattern editors (78, 79) can't be
  opened;
- without it, the melodic pattern editor (74) can't, so the live
  sequencer's EDITOR button on a melodic track does nothing.

```diff
 #if defined MUSIKANDMORE
-  #define _LCDML_DISP_cnt 77
+  #define _LCDML_DISP_cnt 79 // the last LCDML_add() id
 #else
-  #define _LCDML_DISP_cnt 73
+  #define _LCDML_DISP_cnt 74 // the last LCDML_add() id
 #endif
```

Every new page shifts this count, so it may help to keep it next to the menu
list or check it at compile time.

## 4. Pattern editor preview: msp[] out of bounds for TRIO / ANALOG (ui_mdtracker.cpp)

`_mdt_preview_release_all()` and `_mdt_preview_step()` treat every
instrument 6..15 as a multisample player and use `msp[inst - 6]`. `msp` has
`NUM_MULTISAMPLES` (2) entries, so TRIO (8), ANALOG (9) and the unused slots
up to 15 read past the array, and the preview plays on a random channel.

```diff
-    else if (inst > 5 && inst < 16) {
+    else if (inst > 5 && inst < 6 + NUM_MULTISAMPLES) {
       handleNoteOff(msp[inst - 6].midi_channel, n, 0, 0);
```

`_mdt_preview_step()` (`eff_inst`) gets the same change. So do
`process_instrument_track()` and `sendNoteOff()` in sequencer.cpp: they
catch TRIO and ANALOG earlier, but slots 10..15 still read past `msp` there.

## 5. check_internal_sd_card(): snprintf size (MicroDexed-touch.ino)

`snprintf_P(sd_string + 5, sizeof(sd_string), ...)` writes at offset 5 but
passes the whole buffer's size, so it can write 5 bytes past the end. It was
found by Android's FORTIFY checks. 2.0.5 has the fix only in the
`MDT_CIRCLE` branch; the Teensy branch still has the bug.

```diff
-snprintf_P(sd_string + 5, sizeof(sd_string), PSTR("FAT %2d %02dGB"), volume_internal.fatType(), int(volumesize));
+snprintf_P(sd_string + 5, sizeof(sd_string) - 5, PSTR("FAT %2d %02dGB"), volume_internal.fatType(), int(volumesize));
```

With that, the `#ifdef MDT_CIRCLE` around it is gone.

## 6. Braids: reads one sample past the buffer (third-party/Synth_Braids/synth_braids.cpp)

`AudioSynthBraids::update()` reads `buffer[buffer_index + 1]` when
`buffer_index + 1 == AUDIO_BLOCK_SAMPLES`, i.e. `buffer[128]`. That is
undefined behaviour, and GCC 15 used it to drop the loop entirely.

```diff
-        if(buffer_index+1 > AUDIO_BLOCK_SAMPLES){
+        if(buffer_index+1 >= AUDIO_BLOCK_SAMPLES){
           val2 = 0;
```

## 7. Optional: portable code for all builds

These are already in 2.0.5, but only behind `#ifdef MDT_CIRCLE`. They are
correct on the Teensy too, so the commit removes the `#ifdef`s:
- pointer casts through `uintptr_t` (granular.cpp, system_tests.cpp);
- `const char*` results of `strrchr()` / `strstr()` (UI.cpp `basename()`,
  voice_categories.cpp);
- the `EditableValue` templates: they are instantiated in
  editableValue.cpp, with `extern template` in the header. The header's
  explicit instantiations came before the member definitions, so clang
  emitted no members. GCC only gets away with it because it instantiates
  them in every translation unit that includes the header;
- `ui_screensaver_running()`.
