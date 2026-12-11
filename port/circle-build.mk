#
# circle-build.mk - the port's Circle builds put their objects and dependency
# files into one build directory, port/build/circle/<component>/ (e.g.
# build/circle/mdt for app/mdt), instead of next to the sources.
#
# Include after OBJS and VPATH are set and before $(CIRCLEHOME)/Rules.mk,
# whose link rule takes OBJS as it is then. OBJS may name sources in other
# directories (teensycore/Print.o, $(PORT)/devkit/netdebug.o): they are found
# through VPATH, so their file names must be unique within a component.
# Libraries and kernel images stay in the component's directory.
#
# It also sets the sample rate of every component (sample-rate.mk), the same
# in the libraries and the kernel: make MDT_SAMPLE_RATE=N for another (a
# clean build of all components; 44100 or 48000, the DAC's clocks), and
# AUDIO_SILENCE_SKIP.
#
CIRCLE_BUILD_PORT := $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
BUILD ?= $(CIRCLE_BUILD_PORT)/build/circle/$(notdir $(CURDIR))

include $(CIRCLE_BUILD_PORT)/sample-rate.mk
MDT_SAMPLE_RATE ?= $(PORT_SAMPLE_RATE)
DEFINE += -DMDT_SAMPLE_RATE=$(MDT_SAMPLE_RATE) -DAUDIO_SAMPLE_RATE_EXACT=$(MDT_SAMPLE_RATE).0f
# MDT's synths skip rendering while silent: the port's AudioStream.cpp has
# audio_transmit_silence() / audio_silent_updates() (the Teensy builds get
# them from pio_scripts/audio_silence.py)
DEFINE += -DAUDIO_SILENCE_SKIP

OBJS_SOURCES := $(OBJS)
VPATH += $(filter-out ./,$(sort $(dir $(OBJS_SOURCES))))
OBJS := $(addprefix $(BUILD)/,$(notdir $(OBJS_SOURCES)))

ifneq ($(words $(sort $(OBJS))),$(words $(OBJS)))
$(error circle-build.mk: object file names must be unique: $(sort $(notdir $(OBJS_SOURCES))))
endif

$(BUILD)/%.o: %.S | $(BUILD)
	@echo "  AS    $(notdir $@)"
	@$(AS) $(AFLAGS) -c -o $@ $<

$(BUILD)/%.o: %.c | $(BUILD)
	@echo "  CC    $(notdir $@)"
	@$(CC) $(CFLAGS) $(C_STANDARD) -MMD -MP -c -o $@ $<

$(BUILD)/%.o: %.cpp | $(BUILD)
	@echo "  CPP   $(notdir $@)"
	@$(CPP) $(CPPFLAGS) -MMD -MP -c -o $@ $<

$(BUILD):
	@mkdir -p $@

# another rate rebuilds the component
SAMPLE_RATE_STAMP = $(BUILD)/sample-rate
ifneq ($(file <$(SAMPLE_RATE_STAMP)),$(MDT_SAMPLE_RATE))
$(shell mkdir -p $(BUILD))
$(file >$(SAMPLE_RATE_STAMP),$(MDT_SAMPLE_RATE))
endif
$(OBJS): $(SAMPLE_RATE_STAMP)

# Rules.mk's clean removes what is in the component's directory
clean: clean-build
clean-build:
	@rm -rf $(BUILD)

.PHONY: clean-build

# the rules above are not the default goal (Rules.mk's first target is)
.DEFAULT_GOAL :=
