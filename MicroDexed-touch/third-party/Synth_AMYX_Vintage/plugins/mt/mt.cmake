# mt.cmake -- the mt plugin (amyx/dsp/extra_plugins.cmake): mt.c (the amyx adapter, strict C),
# mt_engine.cpp (the engine behind a C interface) and Michi71's PicoFaceMT engine from
# third_party/PicoFaceMT (C++): the engine, the key click, the bank's description (the tapes
# themselves are files: tools/mt_tapes.py).
set(_e ../../third_party/PicoFaceMT)
list(APPEND AMYX_PLUGIN_SOURCES
  ${_e}/src/mello/engine.cpp
  ${_e}/src/data/mello_click.cpp
  ${_e}/src/data/mello_tapes.cpp)
list(APPEND AMYX_PLUGIN_INCLUDE_DIRS ${_e}/include)
list(APPEND AMYX_PLUGIN_COMPILE_OPTIONS $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17> $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)
