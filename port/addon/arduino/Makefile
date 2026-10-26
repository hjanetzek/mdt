#
# Makefile - Arduino/Teensyduino compatibility layer for Circle (libarduino.a)
#
STDLIBHOME	?= ../../../circle-stdlib

include $(STDLIBHOME)/Config.mk

OBJS	= arduino_time.o arduino_core.o sd.o wire.o timertool.o usbhost.o zeromalloc.o \
	  teensycore/Print.o teensycore/Stream.o teensycore/WString.o teensycore/nonstd.o \
	  teensycore/usb_midi.o teensycore/EventResponder.o

include ../../circle-build.mk
include $(CIRCLEHOME)/Rules.mk

INCLUDE := -I include -I teensycore -I ../teensyaudio/include $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE)
CPPFLAGS += -std=gnu++17
DEFINE += -DTEENSY_AUDIO_CIRCLE

EXTRACLEAN = libarduino.a

.DEFAULT_GOAL := libarduino.a

EXTRACLEAN += teensycore/*.o teensycore/*.d

libarduino.a: $(OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(OBJS)

-include $(DEPS)
