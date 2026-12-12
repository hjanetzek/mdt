# CMakeLists.txt - MicroDexed-touch on Android (see ANDROID_PORT_PLAN.md):
# libmdt.so for a NativeActivity, from the shared core (host/core) and the
# Android front end. Built per ABI with the NDK's toolchain file; the APK is
# packaged by tools/android-build.sh.
#
cmake_minimum_required(VERSION 3.20)
project(mdt C CXX)

if(NOT ANDROID)
	message(FATAL_ERROR "configure with the NDK's toolchain file (tools/android-build.sh)")
endif()
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

get_filename_component(PORT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
# the SD card: a FAT image from the APK (assets/sd.img, main.cpp), on FatFs
set(HOST_SD fatfs)
include("${PORT}/host/core/HostCore.cmake")

add_library(native_app_glue STATIC "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")
target_include_directories(native_app_glue PUBLIC "${ANDROID_NDK}/sources/android/native_app_glue")

add_library(mdt SHARED main.cpp androidwindow.cpp aaudioout.cpp amidi.cpp usbhid.cpp $<TARGET_OBJECTS:mdtcore>)
target_compile_options(mdt PRIVATE ${HOST_FRONTEND_FLAGS})
target_link_libraries(mdt PRIVATE mdtcore_link native_app_glue android log aaudio amidi)
# ANativeActivity_onCreate (native_app_glue) is called by the system only
target_link_options(mdt PRIVATE "LINKER:-u,ANativeActivity_onCreate" "LINKER:-z,max-page-size=16384"
	"LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
set_target_properties(mdt PROPERTIES LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
