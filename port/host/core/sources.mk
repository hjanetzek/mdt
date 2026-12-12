#
# sources.mk - the platform independent part of the host builds (core/),
# read by host/core/HostCore.cmake (Linux and Android builds). Objects
# of the port's portable code (app/mdt, hal, addon/arduino, ...) that the
# host builds use as they are are listed here too. The SD card: a directory
# on Linux (HOST_SD_POSIX_OBJS), a FAT image on Android (HOST_SD_FATFS_*:
# the port's SD library on FatFs, from host/third-party/fatfs); HostCore.cmake
# takes one of them (HOST_SD).
#
HOST_CORE_OBJS = hostapp.o hostplatform.o platform_host.o arduino_time_host.o hostaudio.o hostaudioprof.o \
		 hostboard.o hostdisplay.o hostcontrol.o hostcontrols.o hostmidi.o hosthid.o \
		 hoststatus.o

HOST_PORT_OBJS = ili9341emu.o nativefont.o mdtinput.o zynmcp.o \
		 arduino_core.o wire.o timertool.o usbhost.o zeromalloc.o \
		 Print.o Stream.o WString.o nonstd.o usb_midi.o EventResponder.o \
		 AudioStream.o output_i2s.o

HOST_SD_POSIX_OBJS = sd_posix.o

HOST_SD_FATFS_OBJS = diskio_host.o ffsystem_host.o
HOST_SD_FATFS_PORT_OBJS = sd.o ff.o ffunicode.o
