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
CIRCLE_BUILD_PORT := $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
BUILD ?= $(CIRCLE_BUILD_PORT)/build/circle/$(notdir $(CURDIR))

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

# Rules.mk's clean removes what is in the component's directory
clean: clean-build
clean-build:
	@rm -rf $(BUILD)

.PHONY: clean-build

# the rules above are not the default goal (Rules.mk's first target is)
.DEFAULT_GOAL :=
