# md.cmake -- the md plugin (amyx/dsp/extra_plugins.cmake): md.c (the amyx adapter, strict C),
# md_engine.cpp (the engine behind a C interface) and Michi71's PicoFaceMD engine from
# third_party/PicoFaceMD (C++, its own warnings relaxed).
set(_e ../../third_party/PicoFaceMD)
list(APPEND AMYX_PLUGIN_SOURCES
  ${_e}/src/moog/moog.cpp
  ${_e}/src/moog/moog_fx.cpp
  ${_e}/src/moog/moog_params.cpp
  ${_e}/src/moog/moog_presets.cpp
  ${_e}/src/moog/moog_voice.cpp)
list(APPEND AMYX_PLUGIN_INCLUDE_DIRS ${_e}/include)
# the engine's host build (no RP2350 audio_subsystem.h)
list(APPEND AMYX_PLUGIN_DEFINITIONS MOOG_HOST_BUILD=1)
list(APPEND AMYX_PLUGIN_COMPILE_OPTIONS $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
