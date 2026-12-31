# sm.cmake -- the sm plugin (amyx/dsp/extra_plugins.cmake): sm.c (the amyx adapter, strict C),
# sm_engine.cpp (the engine behind a C interface) and Michi71's PicoFaceSM engine from
# third_party/PicoFaceSM (C++).
set(_e ../../third_party/PicoFaceSM)
list(APPEND AMYX_PLUGIN_SOURCES
  ${_e}/src/solina/solina.cpp
  ${_e}/src/solina/solina_ensemble.cpp
  ${_e}/src/solina/solina_keyboard.cpp
  ${_e}/src/solina/solina_phaser.cpp
  ${_e}/src/solina/solina_registers.cpp)
list(APPEND AMYX_PLUGIN_INCLUDE_DIRS ${_e}/include)
# the engine's host build (no RP2350 audio_subsystem.h)
list(APPEND AMYX_PLUGIN_DEFINITIONS SOLINA_HOST_BUILD=1)
list(APPEND AMYX_PLUGIN_COMPILE_OPTIONS $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
