#
# Makefile - T2.1/T2.2: netboot, syslog, UDP control, watchdog, I2C scan
#
STDLIBHOME = ../../../../circle-stdlib
DEVKIT = ../../../devkit

include $(STDLIBHOME)/Config.mk

OBJS	= main.o kernel.o $(DEVKIT)/netdebug.o $(DEVKIT)/crashlog.o

include ../../../circle-build.mk
include $(CIRCLEHOME)/Rules.mk

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) -I $(DEVKIT) $(INCLUDE)
LIBS := $(CIRCLE_STDLIB_LIBS)
CPPFLAGS += -std=c++17

-include $(DEPS)
