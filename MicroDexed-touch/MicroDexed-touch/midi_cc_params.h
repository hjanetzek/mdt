/* =====================================================================
 *  midi_cc_params.h - every parameter a MIDI CC can be mapped to
 *
 *  THIS LIST IS MEANT TO BE EDITED.
 *  - remove a parameter: delete (or comment out) its line. Nothing else
 *    has to change. A saved mapping that pointed to it just stops doing
 *    anything (the MIDI MAPPINGS page shows "-- REMOVED --").
 *  - the order of the lines is the order in the MIDI MAPPINGS page's
 *    destination list. Reorder freely.
 *  - ID: the number stored in the performance's mapping file. It must be
 *    unique (0..254) and must never be reused for something else, or old
 *    mappings would control the wrong parameter. Free ids: 240..254
 *    (and any id of a line you deleted, once you know no saved
 *    performance uses it any more).
 *  - NAME: up to 11 characters, shown after the instrument
 *    ("DX1 CUTOFF", "SMP37 DECAY", "MS2 FLT FROM", ...).
 *  - MIN / MAX: the range a CC (0..127) is spread over. You may narrow it
 *    (e.g. a cutoff only from 20 to 100 for finer control).
 *  - the value type (uint8_t, int8_t, uint16_t, int) is taken from the
 *    field automatically.
 *
 *  Which instance / key / sample a mapping controls is chosen per mapping
 *  (auto-learn takes the one shown on the page, the MIDI MAPPINGS page
 *  has a field for it):
 *    DEXED       instance 1..NUM_DEXED
 *    MICROSYNTH  instance 1..2
 *    ANALOG      instance 1..2 (the field is written as analog_osc[0].x)
 *    TRIO        instance 1..2 (trio_osc[0].x)
 *    DRUM        sample slot of the drum page
 *    SDRUM       key 1..11 of the Synth Drums
 *
 *  Included once, from midi_cc_mapping.h (which is included by UI.cpp).
 * ===================================================================== */

static const scc_param_t SCC_PARAMS[] PROGMEM = {

  //               ID   NAME           MIN  MAX  FIELD
  // ------------------------------------------------------------------ ANALOG
  CC_ANALOG_PRESET( 0, "PRESET"),
  CC_ANALOG(        1, "WAVE",          0,   4,  analog_osc[0].wave),
  CC_ANALOG(        2, "DTN",           0, 127,  analog_osc[0].dtn),
  CC_ANALOG(        3, "MIX",           0, 127,  analog_osc[0].mix),
  CC_ANALOG(        4, "NOIS",          0, 127,  analog_osc[0].nois),
  CC_ANALOG(        5, "ENV>PW",        0, 127,  analog_osc[0].env_to_pw),
  CC_ANALOG(        6, "ENV>CUT",       0, 127,  analog_osc[0].env_to_cut),
  CC_ANALOG(        7, "VEL>CUT",       0, 100,  analog_osc[0].vel_to_cut),
  CC_ANALOG(        8, "KTR",           0, 127,  analog_osc[0].ktr),
  CC_ANALOG(        9, "CUT",           0, 127,  analog_osc[0].cut),
  CC_ANALOG(       10, "RES",           0, 127,  analog_osc[0].res),
  CC_ANALOG(       11, "DRV",           0, 127,  analog_osc[0].drv),
  CC_ANALOG(       12, "ATK",           0, 127,  analog_osc[0].env_attack),
  CC_ANALOG(       13, "DEC",           0, 127,  analog_osc[0].env_decay),
  CC_ANALOG(       14, "SUS",           0, 127,  analog_osc[0].env_sustain),
  CC_ANALOG(       15, "REL",           0, 127,  analog_osc[0].env_release),
  CC_ANALOG(       16, "TRANSP",      -24,  24,  analog_osc[0].transpose),
  CC_ANALOG(       17, "LEVEL",         0, 100,  analog_osc[0].sound_intensity),
  CC_ANALOG(       18, "VEL>VOL",       0, 100,  analog_osc[0].vel_to_amp),
  CC_ANALOG(       19, "REV",           0, 100,  analog_osc[0].rev_send),
  CC_ANALOG(       20, "DLY1",          0, 100,  analog_osc[0].delay_send_1),
  CC_ANALOG(       21, "DLY2",          0, 100,  analog_osc[0].delay_send_2),
  CC_ANALOG(       22, "PAN", PANORAMA_MIN, PANORAMA_MAX, analog_osc[0].pan),

  // ------------------------------------------------------------------ TRIO
  CC_TRIO_PRESET(  23, "PRESET"),
  CC_TRIO(         24, "WAVE",          0,  15,  trio_osc[0].wave),
  CC_TRIO(         25, "INT2",        -24,  24,  trio_osc[0].int2),
  CC_TRIO(         26, "INT3",        -24,  24,  trio_osc[0].int3),
  CC_TRIO(         27, "DTN",           0,  50,  trio_osc[0].dtn),
  CC_TRIO(         28, "PW",            0, 127,  trio_osc[0].pw),
  CC_TRIO(         29, "ENV>PW",        0, 127,  trio_osc[0].env_to_pw),
  CC_TRIO(         30, "ENV>CUT",       0, 127,  trio_osc[0].env_to_cut),
  CC_TRIO(         31, "VEL>CUT",       0, 100,  trio_osc[0].vel_to_cut),
  CC_TRIO(         32, "MODE",          0,   3,  trio_osc[0].mode),
  CC_TRIO(         33, "CUT",           0, 127,  trio_osc[0].cut),
  CC_TRIO(         34, "RES",           0, 127,  trio_osc[0].res),
  CC_TRIO(         35, "KTR",           0, 127,  trio_osc[0].ktr),
  CC_TRIO(         36, "ATK",           0, 127,  trio_osc[0].env_attack),
  CC_TRIO(         37, "DEC",           0, 127,  trio_osc[0].env_decay),
  CC_TRIO(         38, "SUS",           0, 127,  trio_osc[0].env_sustain),
  CC_TRIO(         39, "REL",           0, 127,  trio_osc[0].env_release),
  CC_TRIO(         40, "TRANSP",      -24,  24,  trio_osc[0].transpose),
  CC_TRIO(         41, "LEVEL",         0, 100,  trio_osc[0].sound_intensity),
  CC_TRIO(         42, "VEL>VOL",       0, 100,  trio_osc[0].vel_to_amp),
  CC_TRIO(         43, "REV",           0, 100,  trio_osc[0].rev_send),
  CC_TRIO(         44, "DLY1",          0, 100,  trio_osc[0].delay_send_1),
  CC_TRIO(         45, "DLY2",          0, 100,  trio_osc[0].delay_send_2),
  CC_TRIO(         46, "PAN", PANORAMA_MIN, PANORAMA_MAX, trio_osc[0].pan),

  // ------------------------------------------------------------------ BRAIDS
  //               ID   NAME           MIN  MAX  FIELD                      PAGE ROW
  CC_BRAIDS(       47, "LEVEL",         0, 100,  braids_osc.sound_intensity,      3),
  CC_BRAIDS(       48, "ALGO",          0,  42,  braids_osc.algo,                 4),
  CC_BRAIDS(       49, "COLOR",         0, 255,  braids_osc.color,                5),
  CC_BRAIDS(       50, "TIMBRE",        0, 255,  braids_osc.timbre,               6),
  CC_BRAIDS(       51, "COARSE",      -36,  36,  braids_osc.coarse,               7),
  CC_BRAIDS(       52, "ATTACK",        0, 255,  braids_osc.env_attack,           8),
  CC_BRAIDS(       53, "DECAY",         0, 255,  braids_osc.env_decay,            9),
  CC_BRAIDS(       54, "SUSTAIN",       0,  50,  braids_osc.env_sustain,         10),
  CC_BRAIDS(       55, "RELEASE",       0,  99,  braids_osc.env_release,         11),
  CC_BRAIDS(       56, "FLT MODE",      0,   3,  braids_osc.filter_mode,         12),
  CC_BRAIDS(       57, "FLT FROM",      0, 15000, braids_osc.filter_freq_from,   13),
  CC_BRAIDS(       58, "FLT TO",        0, 15000, braids_osc.filter_freq_to,     14),
  CC_BRAIDS(       59, "FLT RES",       0,  99,  braids_osc.filter_resonance,    15),
  CC_BRAIDS(       60, "FLT SPEED",     0, 999,  braids_osc.filter_speed,        16),
  CC_BRAIDS(       61, "LFO INT",       0, 15000, braids_osc.filter_lfo_intensity, 17),
  CC_BRAIDS(       62, "LFO SPEED",     0, 255,  braids_osc.filter_lfo_speed,    18),
  CC_BRAIDS(       63, "REVERB",        0, REVERB_SEND_MAX, braids_osc.rev_send, 19),
  CC_BRAIDS(       64, "FLANGER",       0, REVERB_SEND_MAX, braids_osc.flanger,  20),
  CC_BRAIDS(       65, "FLG SPREAD",    0, REVERB_SEND_MAX, braids_osc.flanger_spread, 21),
  CC_BRAIDS(       66, "DELAY1",        0, DELAY_LEVEL_MAX, braids_osc.delay_send_1, 22),
  CC_BRAIDS(       67, "DELAY2",        0, DELAY_LEVEL_MAX, braids_osc.delay_send_2, 23),
  CC_BRAIDS(       68, "PAN", PANORAMA_MIN, PANORAMA_MAX, braids_osc.pan,        24),

  // ------------------------------------------------------------------ GRANULAR
#ifdef GRANULAR
  //               ID   NAME           MIN  MAX  FIELD                         ENGINE INDEX
  CC_GRANULAR(     69, "GRAIN SIZE",    0, 100,  granular_params.grain_size,        1),
  CC_GRANULAR(     70, "POSITION",      0, 100,  granular_params.grain_position,    2),
  CC_GRANULAR(     71, "SPREAD",        0, 100,  granular_params.spread,            3),
  CC_GRANULAR(     72, "DENSITY",       0, 100,  granular_params.density,           4),
  CC_GRANULAR(     73, "VOLUME",        0, 100,  granular_params.volume,            5),
  CC_GRANULAR(     74, "PITCH",         0, 100,  granular_params.semitones,         6),
  CC_GRANULAR(     75, "ATTACK",        0, 100,  granular_params.attack,            7),
  CC_GRANULAR(     76, "RELEASE",       0, 100,  granular_params.release,           8),
  CC_GRANULAR(     77, "PLAY MODE",     0,   2,  granular_params.play_mode,        17),
  CC_GRANULAR(     78, "FLT MODE",      0,   3,  granular_params.filter_mode,       9),
  CC_GRANULAR(     79, "FLT FREQ",      0, 100,  granular_params.filter_freq,      10),
  CC_GRANULAR(     80, "FLT RESO",      0, 100,  granular_params.filter_resonance, 11),
  CC_GRANULAR(     81, "REVERB",        0, 100,  granular_params.rev_send,         12),
  CC_GRANULAR(     82, "DELAY1",        0, 100,  granular_params.delay_send_1,     13),
  CC_GRANULAR(     83, "DELAY2",        0, 100,  granular_params.delay_send_2,     14),
  CC_GRANULAR(     84, "PAN",         -99,  99,  granular_params.pan,              15),
#endif

  // ------------------------------------------------------------------ DEXED (per instance)
  //               ID   NAME           MIN  MAX  FIELD of configuration.dexed[0]       WHAT TO UPDATE
  CC_DEXED(        85, "VOLUME", SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, sound_intensity, DXA_VOLUME),
  CC_DEXED(        86, "PAN", PANORAMA_MIN, PANORAMA_MAX,                  pan,             DXA_PAN),
  CC_DEXED(        87, "TRANSPOSE", TRANSPOSE_MIN, TRANSPOSE_MAX,          transpose,       DXA_TRANSPOSE),
  CC_DEXED(        88, "FINE TUNE", TUNE_MIN, TUNE_MAX,                    tune,            DXA_TUNE),
  CC_DEXED(        89, "PORTA MODE", PORTAMENTO_MODE_MIN, PORTAMENTO_MODE_MAX, portamento_mode, DXA_PORTA),
  CC_DEXED(        90, "GLISSANDO", PORTAMENTO_GLISSANDO_MIN, PORTAMENTO_GLISSANDO_MAX, portamento_glissando, DXA_PORTA),
  CC_DEXED(        91, "PORTA TIME", PORTAMENTO_TIME_MIN, PORTAMENTO_TIME_MAX, portamento_time, DXA_PORTA),
  CC_DEXED(        92, "VELO LEVEL", VELOCITY_LEVEL_MIN, VELOCITY_LEVEL_MAX, velocity_level, DXA_NONE),
  CC_DEXED(        93, "MONO/POLY", MONOPOLY_MIN, MONOPOLY_MAX,            monopoly,        DXA_MONO),
  //               ID   NAME           MIN  MAX  ARRAY in configuration.fx            WHAT TO UPDATE
  CC_DEXED_FX(     94, "CUTOFF", FILTER_CUTOFF_MIN, FILTER_CUTOFF_MAX,       filter_cutoff,    DXA_CUTOFF),
  CC_DEXED_FX(     95, "RESONANCE", FILTER_RESONANCE_MIN, FILTER_RESONANCE_MAX, filter_resonance, DXA_RESO),
  CC_DEXED_FX(     96, "CHORUS FRQ", CHORUS_FREQUENCY_MIN, CHORUS_FREQUENCY_MAX, chorus_frequency, DXA_CH_FREQ),
  CC_DEXED_FX(     97, "CHORUS WAV", CHORUS_WAVEFORM_MIN, CHORUS_WAVEFORM_MAX, chorus_waveform, DXA_CH_WAVE),
  CC_DEXED_FX(     98, "CHORUS DPT", CHORUS_DEPTH_MIN, CHORUS_DEPTH_MAX,    chorus_depth,     DXA_CH_DEPTH),
  CC_DEXED_FX(     99, "CHORUS LVL", CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX,    chorus_level,     DXA_CH_LEVEL),
  CC_DEXED_FX(    100, "REVERB", REVERB_SEND_MIN, REVERB_SEND_MAX,          reverb_send,      DXA_REVERB),
  CC_DEXED_FX(    101, "DELAY1", DELAY_LEVEL_MIN, DELAY_LEVEL_MAX,          delay_level1,     DXA_DELAY1),
  CC_DEXED_FX(    102, "DELAY2", DELAY_LEVEL_MIN, DELAY_LEVEL_MAX,          delay_level2,     DXA_DELAY2),
  //               ID   NAME           MIN  MAX  VOICE DATA ADDRESS (dexed.h)
  CC_DEXED_VOICE( 103, "ALGORITHM",     0,  31,  DEXED_VOICE_OFFSET + DEXED_ALGORITHM),
  CC_DEXED_VOICE( 104, "FEEDBACK",      0,   7,  DEXED_VOICE_OFFSET + DEXED_FEEDBACK),
  CC_DEXED_VOICE( 105, "LFO SPEED",     0,  99,  DEXED_VOICE_OFFSET + DEXED_LFO_SPEED),
  CC_DEXED_VOICE( 106, "LFO DELAY",     0,  99,  DEXED_VOICE_OFFSET + DEXED_LFO_DELAY),
  CC_DEXED_VOICE( 107, "LFO PM DEP",    0,  99,  DEXED_VOICE_OFFSET + DEXED_LFO_PITCH_MOD_DEP),
  CC_DEXED_VOICE( 108, "LFO AM DEP",    0,  99,  DEXED_VOICE_OFFSET + DEXED_LFO_AMP_MOD_DEP),
  CC_DEXED_VOICE( 109, "LFO WAVE",      0,   4,  DEXED_VOICE_OFFSET + DEXED_LFO_WAVE),
  // operator parameters: the voice data holds OP6 first, so OPn = (6 - n) * 21 + parameter
  CC_DEXED_VOICE( 110, "OP1 LEVEL",     0,  99,  5 * 21 + DEXED_OP_OUTPUT_LEV),
  CC_DEXED_VOICE( 111, "OP2 LEVEL",     0,  99,  4 * 21 + DEXED_OP_OUTPUT_LEV),
  CC_DEXED_VOICE( 112, "OP3 LEVEL",     0,  99,  3 * 21 + DEXED_OP_OUTPUT_LEV),
  CC_DEXED_VOICE( 113, "OP4 LEVEL",     0,  99,  2 * 21 + DEXED_OP_OUTPUT_LEV),
  CC_DEXED_VOICE( 114, "OP5 LEVEL",     0,  99,  1 * 21 + DEXED_OP_OUTPUT_LEV),
  CC_DEXED_VOICE( 115, "OP6 LEVEL",     0,  99,  0 * 21 + DEXED_OP_OUTPUT_LEV),

  // ------------------------------------------------------------------ EPIANO
  //               ID   NAME           MIN  MAX  FIELD                                 PAGE ROW
  CC_EPIANO(      116, "VOLUME", SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, configuration.epiano.sound_intensity, 0),
  CC_EPIANO(      117, "PAN", PANORAMA_MIN, PANORAMA_MAX,                configuration.epiano.pan,             1),
  CC_EPIANO(      118, "TRANSPOSE", EP_TRANSPOSE_MIN, EP_TRANSPOSE_MAX,  configuration.epiano.transpose,       2),
  CC_EPIANO(      119, "DECAY", EP_DECAY_MIN, EP_DECAY_MAX,              configuration.epiano.decay,           3),
  CC_EPIANO(      120, "RELEASE", EP_RELEASE_MIN, EP_RELEASE_MAX,        configuration.epiano.release,         4),
  CC_EPIANO(      121, "HARDNESS", EP_HARDNESS_MIN, EP_HARDNESS_MAX,     configuration.epiano.hardness,        5),
  CC_EPIANO(      122, "TREBLE", EP_TREBLE_MIN, EP_TREBLE_MAX,           configuration.epiano.treble,          6),
  CC_EPIANO(      123, "STEREO", EP_STEREO_MIN, EP_STEREO_MAX,           configuration.epiano.stereo,          7),
  CC_EPIANO(      124, "TUNE", EP_TUNE_MIN, EP_TUNE_MAX,                 configuration.epiano.tune,            8),
  CC_EPIANO(      125, "DETUNE", EP_DETUNE_MIN, EP_DETUNE_MAX,           configuration.epiano.detune,          9),
  CC_EPIANO(      126, "POLYPHONY", EP_POLYPHONY_MIN, EP_POLYPHONY_MAX,  configuration.epiano.polyphony,      10),
  CC_EPIANO(      127, "VELO SENSE", EP_VELOCITY_SENSE_MIN, EP_VELOCITY_SENSE_MAX, configuration.epiano.velocity_sense, 11),
  CC_EPIANO(      128, "OVERDRIVE", EP_OVERDRIVE_MIN, EP_OVERDRIVE_MAX,  configuration.epiano.overdrive,      12),
  CC_EPIANO(      129, "PAN TREM", EP_PAN_TREMOLO_MIN, EP_PAN_TREMOLO_MAX, configuration.epiano.pan_tremolo,  13),
  CC_EPIANO(      130, "PAN LFO", EP_PAN_LFO_MIN, EP_PAN_LFO_MAX,        configuration.epiano.pan_lfo,        14),
  CC_EPIANO(      131, "CHORUS FRQ", EP_CHORUS_FREQUENCY_MIN, EP_CHORUS_FREQUENCY_MAX, configuration.fx.ep_chorus_frequency, 15),
  CC_EPIANO(      132, "CHORUS WAV", EP_CHORUS_WAVEFORM_MIN, EP_CHORUS_WAVEFORM_MAX, configuration.fx.ep_chorus_waveform, 16),
  CC_EPIANO(      133, "CHORUS DPT", EP_CHORUS_DEPTH_MIN, EP_CHORUS_DEPTH_MAX, configuration.fx.ep_chorus_depth,   17),
  CC_EPIANO(      134, "CHORUS LVL", EP_CHORUS_LEVEL_MIN, EP_CHORUS_LEVEL_MAX, configuration.fx.ep_chorus_level,   18),
  CC_EPIANO(      135, "DELAY1", DELAY_LEVEL_MIN, DELAY_LEVEL_MAX,       configuration.fx.ep_delay_send_1,    19),
  CC_EPIANO(      136, "DELAY2", DELAY_LEVEL_MIN, DELAY_LEVEL_MAX,       configuration.fx.ep_delay_send_2,    20),
  CC_EPIANO(      137, "REVERB", REVERB_SEND_MIN, REVERB_SEND_MAX,       configuration.fx.ep_reverb_send,     21),

  // ------------------------------------------------------------------ MICROSYNTH (per instance)
  //               ID   NAME           MIN  MAX  FIELD of microsynth[0]     PAGE ROW
  CC_MSYNTH(      138, "VOLUME", SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, sound_intensity, 0),
  CC_MSYNTH(      139, "WAVE",          0,   8,  wave,                     1),
  CC_MSYNTH(      140, "COARSE",      -36,  36,  coarse,                   2),
  CC_MSYNTH(      141, "DETUNE",      -99,  99,  detune,                   3),
  CC_MSYNTH(      142, "ATTACK",        0, 254,  env_attack,               4),
  CC_MSYNTH(      143, "DECAY",         0, 254,  env_decay,                5),
  CC_MSYNTH(      144, "SUSTAIN",       0,  50,  env_sustain,              6),
  CC_MSYNTH(      145, "RELEASE",       0,  99,  env_release,              7),
  CC_MSYNTH(      146, "FLT MODE",      0,   3,  filter_osc_mode,          8),
  CC_MSYNTH(      147, "FLT FROM",      0, 15000, filter_osc_freq_from,    9),
  CC_MSYNTH(      148, "FLT TO",        0, 15000, filter_osc_freq_to,     10),
  CC_MSYNTH(      149, "FLT RES",       0,  99,  filter_osc_resonance,    11),
  CC_MSYNTH(      150, "FLT SPEED",     0, 999,  filter_osc_speed,        12),
  CC_MSYNTH(      151, "PWM FROM",      0, 999,  pwm_from,                13),
  CC_MSYNTH(      152, "PWM TO",        0, 999,  pwm_to,                  14),
  CC_MSYNTH(      153, "PWM SPEED",     0,  99,  pwm_speed,               15),
  CC_MSYNTH(      154, "NOISE VOL",     0, 100,  noise_vol,               16),
  CC_MSYNTH(      155, "NOISE DCY",     0, 100,  noise_decay,             17),
  CC_MSYNTH(      156, "NZ FLT MOD",    0,   3,  filter_noise_mode,       19),
  CC_MSYNTH(      157, "NZ FLT FRM",    0, 15000, filter_noise_freq_from, 20),
  CC_MSYNTH(      158, "NZ FLT TO",     0, 15000, filter_noise_freq_to,   21),
  CC_MSYNTH(      159, "NZ FLT RES",    0,  99,  filter_noise_resonance,  22),
  CC_MSYNTH(      160, "NZ FLT SPD",    0, 999,  filter_noise_speed,      23),
  CC_MSYNTH(      161, "LFO INT",       0, 254,  lfo_intensity,           24),
  CC_MSYNTH(      162, "LFO MODE",      0,   2,  lfo_mode,                25),
  CC_MSYNTH(      163, "LFO DELAY",     0, 254,  lfo_delay,               26),
  CC_MSYNTH(      164, "LFO SPEED",     0, 254,  lfo_speed,               27),
  CC_MSYNTH(      165, "REVERB",        0, 100,  rev_send,                28),
  CC_MSYNTH(      166, "CHORUS",        0, 100,  chorus_send,             29),
  CC_MSYNTH(      167, "DELAY1",        0, 100,  delay_send[0],           30),
  CC_MSYNTH(      168, "DELAY2",        0, 100,  delay_send[1],           31),
  CC_MSYNTH(      169, "PAN", PANORAMA_MIN, PANORAMA_MAX, pan,            32),
  CC_MSYNTH(      170, "VEL>FLT",       0, 254,  vel_mod_filter_osc,      34),
  CC_MSYNTH(      171, "VEL>NZ FLT",    0, 254,  vel_mod_filter_noise,    35),

  // ------------------------------------------------------------------ DRUMS (sample drums, per sample slot)
  //               ID   NAME           MIN  MAX  FIELD of drum_config[0]
  CC_DRUM(        172, "VOLUME",        0, 200,  vol_max),
  CC_DRUM(        173, "PAN",         -99,  99,  pan),
  CC_DRUM(        174, "REVERB",        0, 100,  reverb_send),
  CC_DRUM(        175, "DELAY1",        0, 100,  delay1),
  CC_DRUM(        176, "DELAY2",        0, 100,  delay2),
  CC_DRUM(        177, "PITCH",         1, 200,  pitch),
  CC_DRUM(        178, "TUNE",          0, 200,  p_offset),
  CC_DRUM(        179, "ATTACK",        0, 100,  env_attack),
  CC_DRUM(        180, "HOLD",          0, 100,  env_hold),
  CC_DRUM(        181, "DECAY",         0, 100,  env_decay),
  CC_DRUM(        182, "SUSTAIN",       0, 100,  env_sustain),
  CC_DRUM(        183, "RELEASE",       0, 100,  env_release),
  CC_DRUM(        184, "FLT MODE",      0,   3,  filter_mode),
  CC_DRUM(        185, "FLT FREQ",      0, 100,  filter_freq),
  CC_DRUM(        186, "FLT Q",         0, 100,  filter_q),

  // ------------------------------------------------------------------ SYNTH DRUMS (per key)
  // the knobs are named after the key's model on screen ("SD1 TUNE", "SD3 SNAPPY", ...)
  //               ID   NAME           KNOB 0..7
  CC_SDRUM_KNOB(  187, "KNOB 1",        0),
  CC_SDRUM_KNOB(  188, "KNOB 2",        1),
  CC_SDRUM_KNOB(  189, "KNOB 3",        2),
  CC_SDRUM_KNOB(  190, "KNOB 4",        3),
  CC_SDRUM_KNOB(  191, "KNOB 5",        4),
  CC_SDRUM_KNOB(  192, "KNOB 6",        5),
  CC_SDRUM_KNOB(  193, "KNOB 7",        6),
  CC_SDRUM_KNOB(  194, "KNOB 8",        7),
  //               ID   NAME           MIN  MAX  KEY SETTING (synth_drums.h)
  CC_SDRUM_PARAM( 195, "VOLUME",        0, 127,  AudioSynthDrums::P_VOLUME),
  CC_SDRUM_PARAM( 196, "PAN",           0, 127,  AudioSynthDrums::P_PAN),
  CC_SDRUM_PARAM( 197, "PLAY MODE",     0,   5,  AudioSynthDrums::P_MODE),
  CC_SDRUM_PARAM( 198, "DRIVE",         0, 127,  AudioSynthDrums::P_DRIVE),
  CC_SDRUM_PARAM( 199, "RANDOM",        0, 127,  AudioSynthDrums::P_RANDOM),
  CC_SDRUM_PARAM( 200, "REV SEND",      0, 127,  AudioSynthDrums::P_SEND_REVERB),
  CC_SDRUM_PARAM( 201, "DLY1 SEND",     0, 127,  AudioSynthDrums::P_SEND_DELAY1),
  CC_SDRUM_PARAM( 202, "DLY2 SEND",     0, 127,  AudioSynthDrums::P_SEND_DELAY2),
  CC_SDRUM_PARAM( 203, "CUTOFF",        0, 127,  AudioSynthDrums::P_CUTOFF),
  CC_SDRUM_PARAM( 204, "RESONANCE",     0, 127,  AudioSynthDrums::P_RESONANCE),
  CC_SDRUM_PARAM( 205, "FILTER ENV",    0, 127,  AudioSynthDrums::P_FILTER_ENV),
  CC_SDRUM_PARAM( 206, "FLT TYPE",      0,   3,  AudioSynthDrums::P_FILTER_TYPE),
  CC_SDRUM_PARAM( 207, "ATTACK",        0, 127,  AudioSynthDrums::P_ATTACK),
  CC_SDRUM_PARAM( 208, "HOLD",          0, 127,  AudioSynthDrums::P_HOLD),
  CC_SDRUM_PARAM( 209, "DECAY",         0, 127,  AudioSynthDrums::P_DECAY),
  CC_SDRUM_PARAM( 210, "LAG",           0, 127,  AudioSynthDrums::P_LAG),

  // ------------------------------------------------------------------ AMBIENT GARDEN
  // only acts while the Ambient Garden page is open (it borrows Braids and Dexed while it plays).
  // The range is the engine's own (amb.c en_param_info()).
  //               ID   NAME           ENGINE PARAMETER (amb.h)
  CC_AMBIENT(     211, "PAD",           P_PAD),
  CC_AMBIENT(     212, "BELLS",         P_BELLS),
  CC_AMBIENT(     213, "BASS",          P_BASS),
  CC_AMBIENT(     214, "PULSE",         P_PULSE),
  CC_AMBIENT(     215, "DENSITY",       P_DENSITY),
  CC_AMBIENT(     216, "EVOLVE",        P_EVOLVE),
  CC_AMBIENT(     217, "DRIFT",         P_DRIFT),
  CC_AMBIENT(     218, "HITS",          P_HITS),
  CC_AMBIENT(     219, "BRIGHT",        P_BRIGHT),
  CC_AMBIENT(     220, "SWELL",         P_SWELL),
  CC_AMBIENT(     221, "ECHO",          P_ECHO),
  CC_AMBIENT(     222, "REVERB",        P_REVERB),
  CC_AMBIENT(     223, "MOTION",        P_MOTION),
  CC_AMBIENT(     224, "ROOT",          P_ROOT),
  CC_AMBIENT(     225, "MODE",          P_MODE),
  CC_AMBIENT(     226, "FIFTH",         P_FIFTH),
  CC_AMBIENT(     227, "GLIDE",         P_GLIDE),
  CC_AMBIENT(     228, "SWING",         P_SWING),
  CC_AMBIENT(     229, "HATS",          P_HATS),
  CC_AMBIENT(     230, "BELL OCT",      P_BOCT),
  CC_AMBIENT(     231, "BASS OCT",      P_BASSOCT),
  CC_AMBIENT(     232, "ECHO TIME",     P_ETIME),
  CC_AMBIENT(     233, "ROOM SIZE",     P_SIZE),

  // ------------------------------------------------------------------ MIXER
  // the main mixer's levels that no instrument parameter above covers (the
  // instrument strips use the instruments' own VOLUME / LEVEL). They go
  // through the mixer (UI.cpp mx_*), so a muted / soloed-out channel keeps
  // its MUTE and the CC only changes the level it gets back.
  //               ID   NAME           MIXER STRIP (UI.cpp)
  CC_MIXER(       234, "MSP1 LEVEL",    MX_SP1),
  CC_MIXER(       235, "MSP2 LEVEL",    MX_SP2),
  CC_MIXER(       236, "DRUMS LEVEL",   MX_DRM),
  CC_MIXER(       237, "SDRUM LEVEL",   MX_SDR),
  CC_MIXER(       238, "REVERB LVL",    MX_REV),
  CC_MIXER(       239, "MASTER VOL",    MX_MST),
};
