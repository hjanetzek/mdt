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
# display/RA8875.cpp: display driver for other hardware, Teensy only)
MDT_OBJS += apc.o AudioOutputI2S_offline.o braids.o dexed_sd.o dsp_basics.o editableValue.o esp32.o esp_touch.o \
	   filemanager.o granular.o microsynth.o midi_devices.o noisemaker.o PitchSamplePlayer.o psramloader.o \
	   scope.o screensaver.o system_tests.o touchbutton.o touch.o UI.o ui_ra_panel.o valuebutton.o \
	   virtualkeyboard.o virtualtypewriter.o voice_categories.o xiao_midi.o mdtfont.o name.o
# controllers: My Kontrol, the Maschine Jam, the virtual input of external controllers
MDT_OBJS += mykontrol.o mykontrol_protocol.o maschine_jam.o jam_control.o virtual_input.o
MDT_OBJS += amb.o
MDT_OBJS += analog.o analog_engine.o synth_analog.o synth_trio.o trio.o trio_engine.o
MDT_OBJS += Adafruit_FT6206.o ft5xx6_touch.o GSL1680.o ILI9341_t3n.o SparkFun_FT5xx6.o XPT2046_Touchscreen.o
MDT_OBJS += effect_auto_pan.o effect_dynamics.o effect_gate.o effect_modulated_delay.o effect_mono_stereo.o \
	   effect_platervbstereo.o effect_stereo_mono.o effect_stereo_panorama.o MultiBandCompressor.o offline_reverb.o \
	   effect_galactic.o effect_galactic2.o effect_galactic3.o
MDT_OBJS += i2cEncoderMiniLib.o i2c_encoders.o oled_and_led_rings.o
MDT_OBJS += MD_MIDIFile.o MD_MIDIHelper.o MD_MIDITrack.o
# the unified sequencer
MDT_OBJS += seq_shared.o unified_seq_engine.o unified_seq_input.o unified_seq_io.o unified_seq_io_sd.o \
	   unified_seq_output.o unified_seq_record.o unified_seq_store.o unified_seq_tools.o \
	   unified_seq_transport.o unified_seq_ui.o unified_seq_ui_live.o unified_seq_ui_patt.o \
	   unified_seq_ui_song.o unified_seq_ui_tape.o unified_seq_ui_views.o
# Synth Drums (LOOM-8)
MDT_OBJS += d909.o digisophie.o loom_drumline.o synth_drums.o synth_drums_glue.o
# LXR Drums (LXR_DRUMS): MDT's glue, the engine (third-party/Synth_LXR)
MDT_OBJS += lxrdrums.o lxr_engine.o synth_lxr.o
# synth plugins (SYNTH_PLUGINS): the slots, the shared DSP library, the plugins
# the synth engines table (port/ENGINES_PLAN.md)
MDT_OBJS += engines.o mixer_strips.o
MDT_OBJS += plugins.o plugin_dsp.o plugin_testsine.o plugin_minisub.o plugin_j6.o plugin_amyx.o plugin_ob.o
# the J6 plugin's engine (third-party/Synth_J6: PicoVintageSynthCollection's Juno-60)
MDT_OBJS += juno.o juno_fx.o juno_params.o juno_presets.o
# the OB plugin's engine (third-party/Synth_OB: PicoVintageSynthCollection's OB-Xf
# port) and its presets (the Volkov banks, port/tools/obxd_fxb.py)
MDT_OBJS += OB_Engine.o ob_volkov.o
# AMYboard's amyx_dsp plugins (third-party/Synth_AMYX, plugin_amyx.cpp):
# modal_res (Rings) and the MI sources, each object with AMYX_FLAGS and
# AMYX_INCLUDE (third-party/Synth_AMYX/library.json: the same for PlatformIO)
AMYX_OBJS = amyx_modal_res.o amyx_rings_fm_voice.o amyx_rings_part.o amyx_rings_resonator.o \
	   amyx_rings_resources.o amyx_rings_string.o amyx_stmlib_random.o amyx_stmlib_units.o
MDT_OBJS += $(AMYX_OBJS)
# tulipcc's fp_modes.txt: modal_res fast
AMYX_FLAGS = -ffast-math -fno-finite-math-only -ffp-contract=fast
AMYX_INCLUDE = -I $(TP)/Synth_AMYX/amyx -I $(TP)/Synth_AMYX/mi
# amyx-vintage's plugins (third-party/Synth_AMYX_Vintage, GPL-3, plugin_amyx.cpp):
# md (PicoFaceMD), sm (PicoFaceSM), mt (PicoFaceMT), each object with
# AMYXV_INCLUDE (the include dirs amyx-import.sh --vintage prints, all
# plugins' for every object: no header name twice; library.json: the same
# for PlatformIO), amyx's default FP mode (contract: no flags)
AMYXV_OBJS = amyxv_md_md.o amyxv_md_md_engine.o amyxv_md_moog.o amyxv_md_moog_fx.o amyxv_md_moog_params.o \
	   amyxv_md_moog_presets.o amyxv_md_moog_voice.o \
	   amyxv_sm_sm.o amyxv_sm_sm_engine.o amyxv_sm_solina.o amyxv_sm_solina_ensemble.o amyxv_sm_solina_keyboard.o \
	   amyxv_sm_solina_phaser.o amyxv_sm_solina_registers.o \
	   amyxv_mt_mt.o amyxv_mt_mt_engine.o amyxv_mt_engine.o amyxv_mt_mello_click.o amyxv_mt_mello_tapes.o
MDT_OBJS += $(AMYXV_OBJS)
AMYXV_INCLUDE = -I $(TP)/Synth_AMYX_Vintage/plugins/md -I $(TP)/Synth_AMYX_Vintage/third_party/PicoFaceMD/include \
	   -I $(TP)/Synth_AMYX_Vintage/plugins/sm -I $(TP)/Synth_AMYX_Vintage/third_party/PicoFaceSM/include \
	   -I $(TP)/Synth_AMYX_Vintage/plugins/mt -I $(TP)/Synth_AMYX_Vintage/third_party/PicoFaceMT/include

# third-party libraries of MicroDexed-touch
MDT_OBJS += Bounce2.o LCDMenuLib2.o LCDMenuLib2_menu.o MD_REncoder.o Regexp.o \
	   mdaEPiano.o effect_delay_ext8.o extmem8.o \
	   analog_oscillator.o digital_oscillator.o macro_oscillator.o random.o resources.o \
	   settings.o synth_braids.o

MDT_VPATH = $(MDTSRC) $(MDTSRC)/ambient $(MDTSRC)/analog $(MDTSRC)/display $(MDTSRC)/effect \
	  $(MDTSRC)/mam $(MDTSRC)/midi_player $(MDTSRC)/sequencer $(MDTSRC)/synth_drums $(MDTSRC)/lxr_drums $(MDTSRC)/plugins \
	  $(TP)/Bounce2/src $(TP)/LCDMenuLib2/src $(TP)/MD_REncoder/src $(TP)/Regexp/src \
	  $(TP)/Synth_MDA_EPiano/src $(TP)/effect_delay_ext8/src $(TP)/Synth_Braids $(TP)/Synth_LXR/src \
	  $(TP)/Synth_J6/src/juno $(TP)/Synth_AMYX/src $(TP)/Synth_AMYX_Vintage/src $(TP)/Synth_OB/src

# MicroDexed-touch build configuration (like env:psram-*, resistive touch)
MDT_DEFINES = -DCOMPILE_FOR_PSRAM -DPSRAM -DDRUMS_FILTERS -DSMFPLAYER -DGRANULAR -DGLOW \
	      -DUSB_MIDI_AUDIO_SERIAL -DARDUINO_TEENSY41 -DMDT_CIRCLE -DMDT_ZYNTHIAN_V4 \
	      -DAPC=2 -DMY_KONTROL -DMASCHINE_JAM -DLXR_DRUMS -DSYNTH_PLUGINS

MDT_INCLUDE = -I $(PORT)/addon/arduino/include -I $(PORT)/addon/arduino/teensycore \
	   -I $(PORT)/addon/teensyaudio/include -I $(PORT)/../arduino_midi_library/src -I $(TEENSYAUDIO)/utility -I $(TEENSYAUDIO) \
	   -I $(MDTSRC) -I $(TP)/Synth_Dexed/src -I $(TP)/Synth_MDA_EPiano/src -I $(TP)/Synth_Braids \
	   -I $(TP)/LCDMenuLib2/src -I $(TP)/ArduinoJson/src -I $(TP)/Regexp/src -I $(TP)/Bounce2/src \
	   -I $(TP)/MD_REncoder/src -I $(TP)/effect_delay_ext8/src -I $(TP)/Synth_LXR/src -I $(TP)/Synth_J6/include \
	   -I $(TP)/Synth_AMYX/include -I $(TP)/Synth_AMYX_Vintage/include -I $(TP)/Synth_OB/include

# the LXR voice sources, only for lxr_engine.o (they bring their own config.h,
# random.h, mixer.h, ...)
LXR_INCLUDE = -I $(TP)/Synth_LXR/lxr -I $(TP)/Synth_LXR/lxr/shim
