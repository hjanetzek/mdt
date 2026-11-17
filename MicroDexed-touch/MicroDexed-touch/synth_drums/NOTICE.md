# Origin and licences of the files in this folder

Synthesized drums for MicroDexed-touch, built on the drum engine of **LOOM-8**
(<https://github.com/charlesvestal/fm1-loom>, taken at commit `b06215d`; its `fastmath.h` comes from
<https://github.com/charlesvestal/fm1-base>, commit `c8e0599`). The notes below follow LOOM-8's own `LICENSING.md`;
each file also says its licence in its first lines (`SPDX-License-Identifier`).

| File | What it is | Licence |
| --- | --- | --- |
| `synth_drums.h`, `synth_drums.cpp` | the `AudioSynthDrums` class (MicroDexed-touch's own code) | GPL-3.0-only (the project's licence) |
| `loom_drumline.c`, `loom_drumline.h` | LOOM-8's `app/dsp/drumline.c` / `drumline.h`, Copyright (C) 2026 Charles Vestal. **Modified**: the include lines point at the `loom_*` files, the `.pool` memory section is dropped, a third send bus (`DP_SEND3`, `gs3`, `s3`) is added next to the two sends the engine has, and its functions carry `SD_CODE` (see `sd_flash.h`: they run from flash). | MPL-2.0 (`LICENSE-MPL-2.0.txt`) |
| `loom_synth_shim.h` | the parameter layout copied from LOOM-8's `app/dsp/synth.h` (reduced to what the drum engine uses), plus a stand-in that silences the sample model, which this port does not include | MPL-2.0 |
| `d909.c`, `d909.h` | LOOM-8's `app/dsp/d909.c` / `d909.h`: the TR-909 circuit models of 9W9 (athousanddetails, <https://github.com/athousanddetails/schwung-9W9>, itself grown out of ER-99 by Matthew Cieplak, GPL-3.0), through X0X's port to the FM-1. **Modified**: the include of `fastmath.h` is `loom_fastmath.h`, its two constant tables are placed in flash (`D9_FLASH`), the cymbal sampler plays a drum table slot (16-bit PCM) instead of LOOM-8's compressed resource, and its functions carry `SD_CODE` | **GPL-3.0-only** (the project's licence is GPL-3.0, so it combines) |
| `loom_fastmath.h` | fm1-base's `include/fastmath.h`, Copyright (C) 2026 Charles Vestal, renamed to avoid a clash with the project's own `fastmath.h`; **modified** only so that its functions carry `SD_CODE` | MPL-2.0 |
| `digisophie.c`, `digisophie.h`, `digisophie_sin.inc` | digisophie's Sophie core (<https://github.com/soejrd/digisophie>), Copyright (c) 2026 Matt Estela, as vendored by LOOM-8; changed only to place its constant tables (`DS_FLASH`) and its functions (`SD_CODE`) in flash | MIT |

## Models and who they come from

- **x models** (x kick, x snare, x hat, x clap, x tom, x rim, x fm, x noise): ported from MACHINEDRUM
  (<https://github.com/Omodaka9375/machinedrum>), Copyright (c) 2026 Branislav Đalić, MIT, by LOOM-8.
- **sophie**: Sophie (<https://github.com/mestela/schwung-sophie>), Copyright (c) 2026 Matt Estela and the digisophie
  contributors, MIT, through SPH-16's port and LOOM-8.
- **clang**: digisophie's Sophie core (above), MIT.
- **kick, snare, hat, clap, shaker, string (Karplus-Strong), conga, tom, fm**: LOOM-8's own analytic models,
  Copyright (C) 2026 Charles Vestal, MPL-2.0.
- **909 kick, snare, tom, rim shot, clap**: 9W9's TR-909 circuits as LOOM-8 runs them (`d909.c`), GPL-3.0-only.
- **909 hat, open hat, ride, crash**: 9W9's sampler, playing a slot of MicroDexed-touch's drum table (`d909.c` was changed to read 16-bit PCM from there instead of LOOM-8's compressed resource). The original cymbal recordings are in `addon/SD/CUSTOM/9W9/` as `909_HiHat.wav`, `909_Ride.wav` and `909_Crash.wav`: ER-99's samples (Matthew Cieplak, <https://github.com/matthewcieplak/er-99>) as shipped by 9W9, GPL-3.0; the hat converted from 24 to 16 bits. Copy the `9W9` folder to `CUSTOM` on the SD card and load them into custom slots to use them.
- **sample**: plays a slot of MicroDexed-touch's drum table.

MPL-2.0 files stay MPL-2.0 on their own, and MPL-2.0 section 3.3 allows combining them with GPL code, as LOOM-8 does.

## The MIT licence (for the MIT-licensed parts above)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notices and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Starter kits

`addon/SD/SYNTHDRUMS/pb01.json` .. `pb11.json` are Synth Drums global presets (copy the `SYNTHDRUMS` folder to the SD
card). Slot 1 is the default kit; slots 2..11 are
the ten factory kits of LOOM-8 (`tools/gen_kits.py`, MPL-2.0,
Copyright (C) 2026 Charles Vestal: Nylon, Elastane, Wire, Burlap, Sequin, Frayed, Denim, Linen, Velvet, Twill), their
settings translated to this port's model numbers, on the General MIDI drum notes (kick 36, snare 38, closed hat 42, open hat
46, clap 39, low tom 45, high tom 50, conga 64, maracas 70, wood block 76, cowbell 56). LOOM-8's sample bank is not part of this port: Denim and Velvet use
the 909 circuit models where LOOM-8 plays its 909 samples, and the 909 hats and cymbals of Denim and Twill play
MicroDexed-touch's own hat and cymbal samples (drum table slots 60 and 75), so they are silent until those are loaded.
