# bazz-includes.cmake: the include flags of Bazz's own sources (PLUGIN_AMYX_BAZZ,
# private builds only: port/PLUGIN_PLAN_BAZZ.md), read from amyx-bazzline's
# plugins/bazz_voice/bazz_voice.cmake (AMYX_PLUGIN_INCLUDE_DIRS, relative to the
# plugin's directory), for the builds that don't use CMake (Circle):
#   cmake -DMDT_BAZZ_DIR=<amyx-bazzline> -P port/tools/bazz-includes.cmake
# prints "-I<dir> ..." on one line (nothing if the settings file is missing).
# The CMake host build (port/host/core/HostCore.cmake) reads the same file.
if(NOT MDT_BAZZ_DIR)
	message(FATAL_ERROR "bazz-includes.cmake: -DMDT_BAZZ_DIR=<amyx-bazzline> missing")
endif()
set(BAZZ_PLUGIN_DIR "${MDT_BAZZ_DIR}/plugins/bazz_voice")
set(FLAGS "")
if(EXISTS "${BAZZ_PLUGIN_DIR}/bazz_voice.cmake")
	set(AMYX_PLUGIN_INCLUDE_DIRS "")
	include("${BAZZ_PLUGIN_DIR}/bazz_voice.cmake")
	foreach(DIR IN LISTS AMYX_PLUGIN_INCLUDE_DIRS)
		get_filename_component(DIR "${DIR}" ABSOLUTE BASE_DIR "${BAZZ_PLUGIN_DIR}")
		string(APPEND FLAGS " -I${DIR}")
	endforeach()
endif()
string(STRIP "${FLAGS}" FLAGS)
execute_process(COMMAND ${CMAKE_COMMAND} -E echo "${FLAGS}")
