#
# sources.mk - the platform independent part of the host builds (core/),
# read by host/core/HostCore.cmake (Linux and Android builds). Objects
# of the port's portable code (app/mdt, hal, addon/arduino, ...) that the
# host builds use as they are, and FatFs, are listed here too.
#
HOST_CORE_OBJS = hostapp.o hostplatform.o platform_host.o arduino_time_host.o hostaudio.o hostaudioprof.o \
		 diskio_host.o ffsystem_host.o hostboard.o hostdisplay.o hostcontrol.o hostcontrols.o hostmidi.o hosthid.o \
		 hoststatus.o

HOST_PORT_OBJS = ili9341emu.o nativefont.o mdtinput.o zynmcp.o \
		 arduino_core.o sd.o wire.o timertool.o usbhost.o zeromalloc.o \
		 Print.o Stream.o WString.o nonstd.o usb_midi.o EventResponder.o \
		 AudioStream.o output_i2s.o \
		 ff.o ffunicode.o
