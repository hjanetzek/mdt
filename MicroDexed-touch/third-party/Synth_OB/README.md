# Synth_OB: the OB-Xf engine of PicoVintageSynthCollection

The `OB_Engine` (`include/OB_Engine.h`, `src/OB_Engine.cpp`, the parameter
table `include/ob_params.h`) and the OB-Xf engine headers it ports
(`include/obxf/`) of
[PicoVintageSynthCollection](https://github.com/Michi71/PicoVintageSynthCollection)
(`instruments/PicoFaceOB`), GPL-3.0-or-later (`LICENSE`), copied at 26260b2
(v1.26.0-2-g26260b2). MDT's synth plugin OB (`MicroDexed-touch/plugins/plugin_ob.cpp`)
uses it.

The files under `include/obxf/` are OB-Xf source
(https://github.com/surge-synthesizer/OB-Xf, GPL-3.0-or-later, the successor
of OB-Xd 2.11 by Vadim Filatov and discoDSP) with their copyright headers and
the PicoFaceOB port's `PORTED FOR PicoFaceOB` notes unchanged.

Not copied: the collection's preset table `include/ob_presets.h` (351 of
OB-Xf's factory patches; their licences, "largely CC0" per patch in the
`.fxp` files, are not verified), the instrument adapter, its UI and IPC.
