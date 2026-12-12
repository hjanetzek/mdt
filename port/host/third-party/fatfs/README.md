# FatFs (ChaN) for the Android build

ChaN's FatFs R0.16 with patch 2 (http://elm-chan.org/fsw/ff/), copied
unchanged from Circle's `addon/fatfs` (circle-stdlib/libs/circle at
f08797061c4b; its last FatFs change: "addon/fatfs: Update to R0.16 w/patch 2"),
with Circle's configuration (`ffconf.h`: long names, volumes "SD", "SD2", ...,
reentrant). Licence: ChaN's 1-clause BSD-style licence (`LICENSE.txt`, and the
header of each file).

Only the Android build uses it (`HOST_SD=fatfs` in `host/core/HostCore.cmake`):
its SD card is a FAT image (`tools/android-sdimage.sh`), read with
`addon/arduino/sd.cpp` (the Circle build's SD library, which uses Circle's own
copy) and `host/core/diskio_host.cpp`. The Linux build's card is a directory
(`host/core/sd_posix.cpp`).
