#
# mdt-sources.mk - MicroDexed-touch sources of the port, shared by the Circle
# build (app/mdt/Makefile) and the host builds (CMake, cmake/MakeVars.cmake).
# Expects PORT; defines MDT, MDTSRC, TP, TEENSYAUDIO, MDT_OBJS,
# MDT_VPATH, MDT_DEFINES, MDT_INCLUDE and LXR_INCLUDE.
#
MDT ?= $(PORT)/../MicroDexed-touch
MDTSRC = $(MDT)/MicroDexed-touch
TP = $(MDT)/third-party
TEENSYAUDIO ?= $(PORT)/../teensy-audio

# the sketch, converted by tools/ino2cpp.py
MDT_OBJS = sketch.o

# MicroDexed-touch sources (files of disabled features compile to nothing;
# RA8875.cpp: display driver for other hardware, Teensy only)
MDT_OBJS += Adafruit_FT6206.o apc.o arranger.o AudioOutputI2S_offline.o braids.o dexed_sd.o editableValue.o effect_auto_pan.o effect_dynamics.o effect_gate.o effect_modulated_delay.o effect_mono_stereo.o effect_platervbstereo.o effect_stereo_mono.o effect_stereo_panorama.o esp32.o esp_touch.o filemanager.o ft5xx6_touch.o granular.o GSL1680.o i2cEncoderMiniLib.o i2c_encoders.o ILI9341_t3n.o livesequencer.o MD_MIDIFile.o MD_MIDIHelper.o MD_MIDITrack.o microsynth.o midi_devices.o MultiBandCompressor.o noisemaker.o offline_reverb.o oled_and_led_rings.o PitchSamplePlayer.o psramloader.o scope.o screensaver.o sequencer.o SparkFun_FT5xx6.o system_tests.o touchbutton.o touch.o UI.o ui_drum_pattern_editor.o ui_grid_song_editor.o UI_liveseq_editor_shared.o ui_liveseq_pianoroll.o ui_livesequencer.o ui_mdtracker.o ui_melodic_pattern_editor.o ui_ra_panel.o ui_song_arranger.o valuebutton.o virtualkeyboard.o virtualtypewriter.o voice_categories.o xiao_midi.o XPT2046_Touchscreen.o amb.o mdtfont.o name.o maschine_jam.o jam_control.o synthdrums.o seq_ops.o mykontrol.o mykontrol_protocol.o virtual_input.o \
	   analog.o analog_engine.o dsp_basics.o synth_analog.o synth_trio.o trio.o trio_engine.o

# third-party libraries of MicroDexed-touch
MDT_OBJS += Bounce2.o LCDMenuLib2.o LCDMenuLib2_menu.o MD_REncoder.o Regexp.o \
	   mdaEPiano.o effect_delay_ext8.o extmem8.o \
	   analog_oscillator.o digital_oscillator.o macro_oscillator.o random.o resources.o \
	   settings.o synth_braids.o \
	   lxr_engine.o synth_lxr.o

MDT_VPATH = $(MDTSRC) $(TP)/Bounce2/src $(TP)/LCDMenuLib2/src $(TP)/MD_REncoder/src $(TP)/Regexp/src \
	  $(TP)/Synth_MDA_EPiano/src $(TP)/effect_delay_ext8/src $(TP)/Synth_Braids $(TP)/Synth_LXR/src

# MicroDexed-touch build configuration (like env:psram-*, resistive touch)
MDT_DEFINES = -DCOMPILE_FOR_PSRAM -DPSRAM -DDRUMS_FILTERS -DSMFPLAYER -DGRANULAR -DGLOW \
	      -DUSB_MIDI_AUDIO_SERIAL -DARDUINO_TEENSY41 -DMDT_CIRCLE -DMDT_ZYNTHIAN_V4 \
	      -DAPC=2 -DMY_KONTROL -DMASCHINE_JAM -DLXR_DRUMS

MDT_INCLUDE = -I $(PORT)/addon/arduino/include -I $(PORT)/addon/arduino/teensycore \
	   -I $(PORT)/addon/teensyaudio/include -I $(PORT)/../arduino_midi_library/src -I $(TEENSYAUDIO)/utility -I $(TEENSYAUDIO) \
	   -I $(MDTSRC) -I $(TP)/Synth_Dexed/src -I $(TP)/Synth_MDA_EPiano/src -I $(TP)/Synth_Braids \
	   -I $(TP)/LCDMenuLib2/src -I $(TP)/ArduinoJson/src -I $(TP)/Regexp/src -I $(TP)/Bounce2/src \
	   -I $(TP)/MD_REncoder/src -I $(TP)/effect_delay_ext8/src -I $(TP)/Synth_LXR/src

# the LXR voice sources, only for lxr_engine.o (they bring their own config.h,
# random.h, mixer.h, ...)
LXR_INCLUDE = -I $(TP)/Synth_LXR/lxr -I $(TP)/Synth_LXR/lxr/shim

