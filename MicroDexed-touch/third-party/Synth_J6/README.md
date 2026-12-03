# Synth_J6: the Roland Juno-60 engine of PicoVintageSynthCollection

The `Juno` engine (`include/juno`, `src/juno`) of
[PicoVintageSynthCollection](https://github.com/Michi71/PicoVintageSynthCollection)
(`instruments/PicoFaceJ6`), GPL-3.0-or-later (`LICENSE`), copied at 26260b2
(v1.26.0-2-g26260b2). MDT's synth plugin J6 (`MicroDexed-touch/plugins/plugin_j6.cpp`) uses it.

Changes, marked `MDT:`:
- `juno_defs.h`: `JUNO_HOST_BUILD` always (no Pico audio subsystem).

Notes (see `port/PLUGIN_PLAN_PICOVINTAGE.md`):
- `JunoFilter::table_` / `tableSr_` are statics, built by the first
  instance's `setSampleRate()`; MDT renders all instances at 44.1 kHz, so
  later instances find the table built and don't write it.
- The sources carry no Teensy placement (`FLASHMEM`): on the Teensy their
  code would be RAM1 code. The ports don't care; the Teensy builds don't
  enable the plugin slots (`SYNTH_PLUGINS`).
