/*
   MicroDexed-touch: upstream MicroDexed-touch's VintageSynthCollection ids.

   Upstream numbers the collection's engines (VintageSynthCollection's
   include/vsc_config.h, VSC_ID_*) and gives each a sequencer instrument
   (USEQ_INS_VSC + id, 67..81) and a MIDI instrument (MIDI_INST_VSC + id,
   19..33), saved in its useq.txt and performances. This tree has the
   engines as synth plugins instead (amyx-vintage's MD, SM, MT, the native J6
   and OB): an upstream id plays the plugin slot holding the engine's
   plugin (engine_vsc_row(), engines.h), nothing without one; vintage.json,
   upstream's per-engine settings, is imported into those slots
   (dexed_sd.cpp). Names and values as upstream's, so its files load
   unchanged (port/PLUGIN_PLAN_VSC.md, "Upstream compatibility").
*/
#ifndef VSC_IDS_H_
#define VSC_IDS_H_

#ifndef VSC_NUM_ENGINES  // (upstream's vsc_config.h has them)
#define VSC_ID_REFACE_CP 0
#define VSC_ID_JUNO6 1
#define VSC_ID_MINIMOOG 2
#define VSC_ID_SOLINA 3
#define VSC_ID_OBX 4
#define VSC_ID_PROPHETVS 5
#define VSC_ID_MELLOTRON 6
#define VSC_ID_MKS20 7
#define VSC_ID_JV880 8
#define VSC_ID_D50 9
#define VSC_ID_M1 10
#define VSC_ID_CM32L 11  // the CM-32L's four parts: 11..14
#define VSC_ID_CM32L_2 12
#define VSC_ID_CM32L_3 13
#define VSC_ID_CM32L_4 14
#define VSC_NUM_ENGINES 15
#endif

#endif
