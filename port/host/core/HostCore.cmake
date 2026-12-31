# HostCore.cmake - the platform independent part of the host builds, shared
# by the Linux build (host/CMakeLists.txt) and the Android build: the object
# library mdtcore with host/core, the port's portable code, Teensy Audio,
# Synth_Dexed, MicroDexed-touch and its sketch (converted by tools/ino2cpp.py).
# The source lists are the Circle build's (*.mk, read by cmake/MakeVars.cmake).
#
#   set(PORT <port directory>) and include(); then link a front end with
#   $<TARGET_OBJECTS:mdtcore> and the options of target mdtcore_link
#   HOST_SD: the SD card's backend, set before include(): "posix" (default,
#   Linux: a directory, core/sd_posix.cpp; host_sd_dir()) or "fatfs"
#   (Android: a FAT image, addon/arduino/sd.cpp on FatFs from
#   host/third-party/fatfs, core/diskio_host.cpp; host_sd_image())

include("${PORT}/cmake/MakeVars.cmake")

# gnu++17 exactly, as the other builds (C++20's std::lerp clashes with MDT's lerp)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

if(NOT HOST_SD)
	set(HOST_SD posix)
endif()
if(NOT HOST_SD MATCHES "^(posix|fatfs)$")
	message(FATAL_ERROR "HOST_SD: posix or fatfs")
endif()

mk_read("${PORT}/app/mdt/mdt-sources.mk")
set(SYNTHDEXED "${MDT}/third-party/Synth_Dexed/src")
mk_read("${PORT}/addon/teensyaudio/sources.mk")
mk_read("${PORT}/addon/synthdexed/sources.mk")
mk_read("${PORT}/host/core/sources.mk")
if(HOST_SD STREQUAL "fatfs")
	list(APPEND HOST_CORE_OBJS ${HOST_SD_FATFS_OBJS})
	list(APPEND HOST_PORT_OBJS ${HOST_SD_FATFS_PORT_OBJS})
else()
	list(APPEND HOST_CORE_OBJS ${HOST_SD_POSIX_OBJS})
endif()

# like the Makefiles' VPATH: the port's own directories first (AudioStream.cpp,
# usb_midi.cpp, ...)
set(HOST_CORE_DIRS "${PORT}/host/core" "${PORT}/app/mdt" "${PORT}/hal/zynthian_v4"
	"${PORT}/addon/arduino" "${PORT}/addon/arduino/teensycore" "${PORT}/addon/teensyaudio"
	"${TEENSYAUDIO}" "${TEENSYAUDIO}/utility" "${SYNTHDEXED}" ${MDT_VPATH}
	"${PORT}/host/third-party/fatfs")

list(REMOVE_ITEM MDT_OBJS sketch.o)
mk_sources(HOST_CORE_SOURCES "${HOST_CORE_OBJS}" "${HOST_CORE_DIRS}")
mk_sources(HOST_PORT_SOURCES "${HOST_PORT_OBJS};${TEENSYAUDIO_OBJS};${SYNTHDEXED_OBJS};${MDT_OBJS}" "${HOST_CORE_DIRS}")

mk_flag_values(MDT_INCLUDE_DIRS "-I" "${MDT_INCLUDE}")
# MDT_MULTITOUCH: touch.cpp asks circle_touch_more() (hostdisplay.cpp) for the
# 2nd to 4th finger (the virtual keyboard plays a note per finger)
set(HOST_DEFINES ${MDT_DEFINES} -DMDT_HOST -DMDT_MULTITOUCH -DTEENSY_AUDIO_CIRCLE -DTEENSY_AUDIO_GENERIC_DSP)
# MDT's synths skip rendering while silent: the port's AudioStream.cpp has
# audio_transmit_silence() / audio_silent_updates() (as circle-build.mk; the
# Teensy builds get them from pio_scripts/audio_silence.py)
list(APPEND HOST_DEFINES -DAUDIO_SILENCE_SKIP)
# the audio block (frames per update of the audio graph, AudioStream.h);
# empty: 128. Smaller blocks: less latency where the block is the period
# (Circle), finer timing; more per-block cost
set(MDT_AUDIO_BLOCK_SAMPLES "" CACHE STRING "the audio block in frames (empty: 128)")
if(MDT_AUDIO_BLOCK_SAMPLES)
	list(APPEND HOST_DEFINES -DAUDIO_BLOCK_SAMPLES=${MDT_AUDIO_BLOCK_SAMPLES})
endif()
# the engine's sample rate (MicroDexed-touch's sample_rate.h; its third-party
# engines follow it) and the audio library's (AudioStream.h), always set:
# default the port's rate (sample-rate.mk, 48000), -DMDT_SAMPLE_RATE=44100 for
# the Teensy's (the SD card content to match: tools/sdcontent.py --rate N DIR)
mk_read("${PORT}/sample-rate.mk")
set(MDT_SAMPLE_RATE "${PORT_SAMPLE_RATE}" CACHE STRING
	"the engine's sample rate in Hz (default: port/sample-rate.mk)")
if(NOT MDT_SAMPLE_RATE)		# a cache from before (empty: then 44100)
	set_property(CACHE MDT_SAMPLE_RATE PROPERTY VALUE "${PORT_SAMPLE_RATE}")
endif()
if(NOT MDT_SAMPLE_RATE MATCHES "^[1-9][0-9]*$")
	message(FATAL_ERROR "MDT_SAMPLE_RATE: a rate in Hz, e.g. 48000 or 44100")
endif()
message(STATUS "MDT_SAMPLE_RATE: ${MDT_SAMPLE_RATE} Hz")
list(APPEND HOST_DEFINES -DMDT_SAMPLE_RATE=${MDT_SAMPLE_RATE}
	-DAUDIO_SAMPLE_RATE_EXACT=${MDT_SAMPLE_RATE}.0f)
# the benchmark's device name from the device itself (the host flags carry
# MDT_CIRCLE / MDT_ZYNTHIAN_V4: audio_benchmark.h would name it RASPBERRY PI 4)
list(APPEND HOST_DEFINES "-DMDT_DEVICE_NAME=host_device_name()")
# Bazz (PLUGIN_AMYX_BAZZ): amyx-bazzline's bazz_voice, compiled from a local
# checkout of it (https://github.com/hjanetzek/amyx-bazzline); empty: not
# built. PRIVATE BUILDS ONLY: its voice is LXR02 Open-Source code
# (non-commercial), which GPL-3 distribution forbids, so a binary built with
# it must not be distributed, released or packaged (port/PLUGIN_PLAN_BAZZ.md;
# port/ci and port/packaging refuse it)
set(MDT_BAZZ_DIR "" CACHE PATH
	"an amyx-bazzline checkout: adds the Bazz plugin (non-commercial licence: private builds only)")
if(MDT_BAZZ_DIR)
	set(BAZZ_SOURCES "${MDT_BAZZ_DIR}/plugins/bazz_voice/bazz_voice.c"
		"${MDT_BAZZ_DIR}/plugins/bazz_voice/bazz_dsp.c" "${MDT_BAZZ_DIR}/plugins/bazz_voice/bazz_tables.c")
	foreach(SOURCE IN LISTS BAZZ_SOURCES)
		if(NOT EXISTS "${SOURCE}")
			message(FATAL_ERROR "MDT_BAZZ_DIR: no ${SOURCE}")
		endif()
	endforeach()
	message(WARNING "MDT_BAZZ_DIR: with Bazz (LXR02 Open-Source licence, non-commercial): "
		"for private use only, don't distribute this build")
	list(APPEND HOST_DEFINES -DPLUGIN_AMYX_BAZZ)
	# the plugin's own include directories, from its amyx settings file
	# (plugins/bazz_voice/bazz_voice.cmake: AMYX_PLUGIN_INCLUDE_DIRS, relative
	# to the plugin's directory; since amyx-bazzline 0d51d71 bazz_tables.c
	# compiles Erica Synths' wavetable.c, which needs its Core/Inc and shims)
	set(BAZZ_PLUGIN_DIR "${MDT_BAZZ_DIR}/plugins/bazz_voice")
	set(BAZZ_INCLUDE_DIRS "")
	if(EXISTS "${BAZZ_PLUGIN_DIR}/bazz_voice.cmake")
		set(AMYX_PLUGIN_INCLUDE_DIRS "")
		include("${BAZZ_PLUGIN_DIR}/bazz_voice.cmake")
		foreach(DIR IN LISTS AMYX_PLUGIN_INCLUDE_DIRS)
			get_filename_component(DIR "${DIR}" ABSOLUTE BASE_DIR "${BAZZ_PLUGIN_DIR}")
			list(APPEND BAZZ_INCLUDE_DIRS "${DIR}")
		endforeach()
		unset(AMYX_PLUGIN_INCLUDE_DIRS)
	endif()
endif()
set(HOST_INCLUDES "${PORT}/host/shim" "${PORT}/host/core" ${MDT_INCLUDE_DIRS} "${PORT}/app/mdt"
	"${PORT}/hal/zynthian_v4")

# the flags of every host source (also the sketch's preprocessing)
set(HOST_FLAGS -fsigned-char -ffunction-sections -fdata-sections
	-include "${PORT}/host/shim/hostcompat.h" ${HOST_DEFINES})
foreach(DIR IN LISTS HOST_INCLUDES)
	list(APPEND HOST_FLAGS "-I${DIR}")
endforeach()
# <fatfs/ff.h> (sd.cpp, diskio_host.cpp): FatFs, as Circle's addon/fatfs
if(HOST_SD STREQUAL "fatfs")
	list(APPEND HOST_FLAGS "-idirafter${PORT}/host/third-party")
endif()
# 32-bit ARM with GCC: the LXR effects use __fp16, which GCC knows there only
# with a format (clang without it); and GCC vectorises float code with NEON
# only with -funsafe-math-optimizations (NEON flushes denormals): on the S3
# (Cortex-A7) a third less audio load, no more xruns
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^arm" AND CMAKE_SIZEOF_VOID_P EQUAL 4
	AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	list(APPEND HOST_FLAGS -mfp16-format=ieee -funsafe-math-optimizations)
endif()

option(SANITIZE "AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(SANITIZE)
	list(APPEND HOST_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()

# the sketch
set(HOST_SKETCH "${CMAKE_CURRENT_BINARY_DIR}/sketch.cpp")
# preprocessed like the other sources, also when cross compiling (Android)
set(HOST_SKETCH_FLAGS ${HOST_FLAGS})
if(CMAKE_CXX_COMPILER_TARGET)
	list(PREPEND HOST_SKETCH_FLAGS "--target=${CMAKE_CXX_COMPILER_TARGET}")
endif()
if(CMAKE_SYSROOT)
	list(PREPEND HOST_SKETCH_FLAGS "--sysroot=${CMAKE_SYSROOT}")
endif()
separate_arguments(CXX_EXTRA_FLAGS UNIX_COMMAND "${CMAKE_CXX_FLAGS}")
add_custom_command(OUTPUT "${HOST_SKETCH}"
	COMMAND python3 "${PORT}/tools/ino2cpp.py" "${MDTSRC}/MicroDexed-touch.ino" "${HOST_SKETCH}"
		-- "${CMAKE_CXX_COMPILER}" ${CXX_EXTRA_FLAGS}
		-std=gnu++17 ${HOST_SKETCH_FLAGS} -E
	DEPENDS "${MDTSRC}/MicroDexed-touch.ino" "${PORT}/tools/ino2cpp.py"
	COMMENT "INO MicroDexed-touch.ino"
	VERBATIM COMMAND_EXPAND_LISTS)

add_library(mdtcore OBJECT ${HOST_CORE_SOURCES} ${HOST_PORT_SOURCES} "${HOST_SKETCH}")
target_compile_options(mdtcore PRIVATE ${HOST_FLAGS})
set_source_files_properties("${HOST_SKETCH}" PROPERTIES INCLUDE_DIRECTORIES "${MDTSRC}")
# warnings for the host code only (the rest is upstream code)
set_source_files_properties(${HOST_PORT_SOURCES} "${HOST_SKETCH}" PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(${HOST_CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wno-unused-parameter")
# the LXR voice sources (lxr_engine.c includes them): their own include
# directories, and C17 (C23 makes their "f()" declarations prototypes)
mk_flag_values(LXR_INCLUDE_DIRS "-I" "${LXR_INCLUDE}")
set(LXR_ENGINE_SOURCE ${HOST_PORT_SOURCES})
list(FILTER LXR_ENGINE_SOURCE INCLUDE REGEX "/lxr_engine\\.c$")
set_property(SOURCE ${LXR_ENGINE_SOURCE} APPEND PROPERTY INCLUDE_DIRECTORIES ${LXR_INCLUDE_DIRS})
set_property(SOURCE ${LXR_ENGINE_SOURCE} APPEND PROPERTY COMPILE_OPTIONS "-std=gnu17")
# AMYboard's amyx_dsp plugins (Synth_AMYX): their include directories and FP mode
mk_flag_values(AMYX_INCLUDE_DIRS "-I" "${AMYX_INCLUDE}")
mk_sources(AMYX_SOURCES "${AMYX_OBJS}" "${HOST_CORE_DIRS}")
set_property(SOURCE ${AMYX_SOURCES} APPEND PROPERTY INCLUDE_DIRECTORIES ${AMYX_INCLUDE_DIRS})
set_property(SOURCE ${AMYX_SOURCES} APPEND PROPERTY COMPILE_OPTIONS ${AMYX_FLAGS})
# amyx-vintage's plugins (Synth_AMYX_Vintage): their include directories
mk_flag_values(AMYXV_INCLUDE_DIRS "-I" "${AMYXV_INCLUDE}")
mk_sources(AMYXV_SOURCES "${AMYXV_OBJS}" "${HOST_CORE_DIRS}")
set_property(SOURCE ${AMYXV_SOURCES} APPEND PROPERTY INCLUDE_DIRECTORIES ${AMYXV_INCLUDE_DIRS})

# Bazz's sources (MDT_BAZZ_DIR): C, amyx's FP mode "contract" (its default)
if(MDT_BAZZ_DIR)
	target_sources(mdtcore PRIVATE ${BAZZ_SOURCES})
	set_property(SOURCE ${BAZZ_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -ffp-contract=fast -w)
	# its include directories for its own sources only: they hold headers with the
	# same names as MDT's LXR engine (Soundengine/config.h, wavetable.h)
	set_property(SOURCE ${BAZZ_SOURCES} APPEND PROPERTY INCLUDE_DIRECTORIES ${BAZZ_INCLUDE_DIRS})
endif()

# link options of a front end, like the Circle build: unused code is dropped
# (and may call undefined functions); allocations are zeroed
# (addon/arduino/zeromalloc.cpp)
add_library(mdtcore_link INTERFACE)
target_link_options(mdtcore_link INTERFACE "LINKER:--gc-sections" "LINKER:--wrap=malloc")
if(SANITIZE)
	target_link_options(mdtcore_link INTERFACE -fsanitize=address,undefined)
endif()
find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)
target_link_libraries(mdtcore_link INTERFACE Threads::Threads ZLIB::ZLIB)

# for the front ends' sources
set(HOST_FRONTEND_FLAGS ${HOST_FLAGS} -Wall -Wno-unused-parameter)
