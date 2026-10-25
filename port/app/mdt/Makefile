#
# Makefile - MicroDexed-touch on Circle (Zynthian V4)
#
STDLIBHOME = ../../../circle-stdlib
PORT = ../..
MDT = $(PORT)/../MicroDexed-touch
MDTSRC = $(MDT)/MicroDexed-touch
TP = $(MDT)/third-party
TEENSYAUDIO = $(PORT)/../teensy-audio
VARPLAY = $(PORT)/../teensy-variable-playback/src

include $(STDLIBHOME)/Config.mk

# the Circle kernel and the port's support code
OBJS	= main.o kernel.o ili9341emu.o nativefont.o mdtdisplay.o mdtinput.o mdttouch.o mdtusbmidi.o mdtnicontrol.o \
	  $(PORT)/devkit/netdebug.o $(PORT)/devkit/crashlog.o $(PORT)/devkit/audiotestdevice.o \
	  $(PORT)/hal/zynthian_v4/zynadac.o $(PORT)/hal/zynthian_v4/zynscreen.o $(PORT)/hal/zynthian_v4/zynmcp.o $(PORT)/hal/zynthian_v4/zyntouch.o

# the sketch, converted by tools/ino2cpp.py
OBJS	+= sketch.o

# MicroDexed-touch sources (files of disabled features compile to nothing;
# RA8875.cpp: display driver for other hardware, Teensy only)
OBJS	+= Adafruit_FT6206.o apc.o arranger.o AudioOutputI2S_offline.o braids.o dexed_sd.o editableValue.o effect_auto_pan.o effect_dynamics.o effect_gate.o effect_modulated_delay.o effect_mono_stereo.o effect_platervbstereo.o effect_stereo_mono.o effect_stereo_panorama.o esp32.o esp_touch.o filemanager.o ft5xx6_touch.o granular.o GSL1680.o i2cEncoderMiniLib.o i2c_encoders.o ILI9341_t3n.o livesequencer.o MD_MIDIFile.o MD_MIDIHelper.o MD_MIDITrack.o microsynth.o midi_devices.o MultiBandCompressor.o noisemaker.o offline_reverb.o oled_and_led_rings.o PitchSamplePlayer.o psramloader.o scope.o screensaver.o sequencer.o SparkFun_FT5xx6.o system_tests.o touchbutton.o touch.o UI.o ui_drum_pattern_editor.o ui_grid_song_editor.o UI_liveseq_editor_shared.o ui_liveseq_pianoroll.o ui_livesequencer.o ui_mdtracker.o ui_melodic_pattern_editor.o ui_ra_panel.o ui_song_arranger.o valuebutton.o virtualkeyboard.o virtualtypewriter.o voice_categories.o xiao_midi.o XPT2046_Touchscreen.o amb.o mdtfont.o name.o circle_ni.o

# third-party libraries of MicroDexed-touch
OBJS	+= Bounce2.o LCDMenuLib2.o LCDMenuLib2_menu.o MD_REncoder.o Regexp.o \
	   mdaEPiano.o effect_delay_ext8.o extmem8.o \
	   analog_oscillator.o digital_oscillator.o macro_oscillator.o random.o resources.o \
	   settings.o synth_braids.o

VPATH	= $(MDTSRC) $(TP)/Bounce2/src $(TP)/LCDMenuLib2/src $(TP)/MD_REncoder/src $(TP)/Regexp/src \
	  $(TP)/Synth_MDA_EPiano/src $(TP)/effect_delay_ext8/src $(TP)/Synth_Braids

# like the Teensy build: unused code is dropped (and may call undefined
# functions, e.g. ILI9341_t3n::drawFontChar)
GC_SECTIONS = 1

# allocations are zeroed, as MicroDexed-touch expects (arduino/zeromalloc.cpp)
LDFLAGS += --wrap=malloc

include $(CIRCLEHOME)/Rules.mk

# MicroDexed-touch build configuration (like env:psram-*, resistive touch)
MDT_DEFINES = -DCOMPILE_FOR_PSRAM -DPSRAM -DDRUMS_FILTERS -DSMFPLAYER -DGRANULAR -DGLOW \
	      -DUSB_MIDI_AUDIO_SERIAL -DARDUINO_TEENSY41 -DMDT_CIRCLE -DMDT_ZYNTHIAN_V4

DEFINE	+= $(MDT_DEFINES) -DTEENSY_AUDIO_CIRCLE -DTEENSY_AUDIO_GENERIC_DSP

INCLUDE := -I $(PORT)/addon/arduino/include -I $(PORT)/addon/arduino/teensycore \
	   -I $(PORT)/addon/teensyaudio/include -I $(PORT)/../arduino_midi_library/src -I $(TEENSYAUDIO)/utility -I $(TEENSYAUDIO) \
	   -I $(MDTSRC) -I $(TP)/Synth_Dexed/src -I $(TP)/Synth_MDA_EPiano/src -I $(TP)/Synth_Braids \
	   -I $(TP)/LCDMenuLib2/src -I $(TP)/ArduinoJson/src -I $(TP)/Regexp/src -I $(TP)/Bounce2/src \
	   -I $(TP)/MD_REncoder/src -I $(TP)/effect_delay_ext8/src -I $(VARPLAY) \
	   $(CIRCLE_STDLIB_INCLUDES) -I . -I $(PORT)/devkit -I $(PORT)/hal/zynthian_v4 $(INCLUDE)

LIBS := $(PORT)/addon/synthdexed/libsynthdexed.a $(PORT)/addon/teensyaudio/libteensyaudio.a \
	$(PORT)/addon/arduino/libarduino.a $(CIRCLEHOME)/lib/sound/libsound.a \
	$(CIRCLEHOME)/addon/tftpfileserver/libtftpfileserver.a $(CIRCLEHOME)/addon/nicontrol/libnicontrol.a $(CIRCLE_STDLIB_LIBS)

CPPFLAGS += -std=gnu++17

sketch.cpp: $(MDTSRC)/MicroDexed-touch.ino $(PORT)/tools/ino2cpp.py
	@echo "  INO   $<"
	@python3 $(PORT)/tools/ino2cpp.py $(INO2CPP_FLAGS) $< $@ -- $(CPP) $(CPPFLAGS) -E

EXTRACLEAN = sketch.cpp

# LIBS is set after Rules.mk, whose link rule does not see it
$(TARGET).img: $(LIBS)

-include $(DEPS)
