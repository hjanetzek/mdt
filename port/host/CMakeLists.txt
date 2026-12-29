# CMakeLists.txt - MicroDexed-touch on the Linux desktop (see LINUX_BUILD_PLAN.md)
#
#   cmake -S host -B host/build -G Ninja && cmake --build host/build   -> host/build/mdt
#   options: -DSANITIZE=ON, -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang
#   needs SDL2, zlib, ALSA; JACK output when libjack is found (-DJACK=OFF: without)
#
cmake_minimum_required(VERSION 3.20)
project(mdt C CXX)

if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# 64-bit file offsets on 32-bit glibc (armv7, e.g. Arch Linux ARM on a Pi 2):
# else stat() and statvfs() of large files and file systems fail (EOVERFLOW;
# the SD card directory, core/sd_posix.cpp); musl and 64-bit systems have
# them anyway
add_compile_definitions(_FILE_OFFSET_BITS=64)

get_filename_component(PORT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
include(core/HostCore.cmake)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)

# the Linux front end: SDL window and audio, ALSA MIDI, hidraw
add_executable(mdt linux/main.cpp linux/hostwindow.cpp linux/sdlaudio.cpp linux/alsamidi.cpp
	linux/hidraw.cpp linux/memlock.cpp linux/zynboard.cpp $<TARGET_OBJECTS:mdtcore>)
target_compile_options(mdt PRIVATE ${HOST_FRONTEND_FLAGS})
# buffer overflows in string functions abort, as on Android (bionic), where
# this found a snprintf() size error in MDT
target_compile_definitions(mdtcore PRIVATE _FORTIFY_SOURCE=2)
target_compile_definitions(mdt PRIVATE _FORTIFY_SOURCE=2)
target_include_directories(mdt PRIVATE linux)
target_link_libraries(mdt PRIVATE mdtcore_link PkgConfig::SDL2 PkgConfig::ALSA)

# the DRM display without SDL video (linux/drmdisplay.h, --display drm), optional
pkg_check_modules(LIBDRM IMPORTED_TARGET libdrm)
if(LIBDRM_FOUND)
	target_sources(mdt PRIVATE linux/drmdisplay.cpp)
	target_compile_definitions(mdt PRIVATE MDT_DRM)
	target_link_libraries(mdt PRIVATE PkgConfig::LIBDRM)
endif()

# a Zynthian V4 kit's encoders and switches (linux/zynboard.h, --input zynthian):
# sampled after its MCP23017's interrupts with libgpiod 2.x, else polled
option(GPIOD "libgpiod (2.x) for the Zynthian V4 kit's MCP23017 interrupts, if found" ON)
if(GPIOD)
	pkg_check_modules(GPIOD IMPORTED_TARGET libgpiod>=2)
endif()
if(GPIOD_FOUND)
	target_compile_definitions(mdt PRIVATE MDT_GPIOD)
	target_link_libraries(mdt PRIVATE PkgConfig::GPIOD)
	message(STATUS "libgpiod: yes (${GPIOD_VERSION})")
else()
	message(STATUS "libgpiod: no (--input zynthian polls)")
endif()

# the JACK output (linux/jackaudio.h), optional
option(JACK "JACK audio output, if libjack is found" ON)
if(JACK)
	pkg_check_modules(JACK IMPORTED_TARGET jack)
endif()
if(JACK_FOUND)
	target_sources(mdt PRIVATE linux/jackaudio.cpp linux/jackmidi.cpp)
	target_compile_definitions(mdt PRIVATE MDT_JACK)
	target_link_libraries(mdt PRIVATE PkgConfig::JACK)
	message(STATUS "JACK output: yes (${JACK_VERSION})")
else()
	message(STATUS "JACK output: no")
endif()
# the control command "page" names the open page by its function (dladdr())
target_link_options(mdt PRIVATE "LINKER:--export-dynamic-symbol=_Z*UI_func_*")
