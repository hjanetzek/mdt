#
# sample-rate.mk - the sample rate of the port's builds (Circle on the Pi,
# the Linux desktop build, Android, the Alpine package), in Hz: MicroDexed-
# touch, its engines and the audio library run at it (-DMDT_SAMPLE_RATE,
# -DAUDIO_SAMPLE_RATE_EXACT), the Pi's DAC (hal/zynthian_v4/zynadac.cpp) and
# the host builds' audio outputs open their devices at it, and the SD card
# content is resampled to it (tools/sdcontent.py).
#
# 48 kHz: the rate of most audio devices, JACK and PipeWire setups (no
# resampling on output) and of Rings and other Mutable Instruments code. The
# Teensy stays at 44.1 kHz (its I2S is fixed at 44117.6 Hz; MicroDexed-
# touch's sample_rate.h, which only applies without the define).
#
# Read by circle-build.mk, host/core/HostCore.cmake (cmake/MakeVars.cmake)
# and tools/sdcontent.py. Another rate for one build: make MDT_SAMPLE_RATE=N
# (Circle), cmake -DMDT_SAMPLE_RATE=N (host builds), sdcontent.py --rate N
# (the Linux build's SD directory), mksdimage.sh --rate N (images).
# 44100 and 48000 are the rates the Pi's DAC clocks support.
#
PORT_SAMPLE_RATE = 48000
