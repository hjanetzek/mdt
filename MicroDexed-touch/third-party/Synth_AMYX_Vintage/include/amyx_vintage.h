/*
   MDT: the amyx descriptors of Synth_AMYX_Vintage's plugins, for
   MicroDexed-touch's adapter (plugins/plugin_amyx.cpp includes this header:
   PlatformIO's dependency finder then builds the library). The plugins'
   sources compile against Synth_AMYX's amyx_dsp.h.
*/
#ifndef AMYX_VINTAGE_H_
#define AMYX_VINTAGE_H_

#include <amyx_dsp.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const amyx_dsp_plugin_t amyx_dsp_plugin_md;  // MD: PicoFaceMD (plugins/md)
extern const amyx_dsp_plugin_t amyx_dsp_plugin_sm;  // SM: PicoFaceSM (plugins/sm)
extern const amyx_dsp_plugin_t amyx_dsp_plugin_mt;  // MT: PicoFaceMT (plugins/mt; its tapes: files, amyx API 10)

#ifdef __cplusplus
}
#endif

#endif
