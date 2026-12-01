# Zynthian V4 target hardware (as discovered 2026-10-24)

Source: stock Zynthian OS on the device (192.168.178.91). Raw dumps are in `dumps/`.

## Board
- Raspberry Pi 4 Model B Rev 1.4, 2 GB (`b03114`), serial `1000000025750cd1`, MAC `e4:5f:01:07:b1:a1`
- Zynthian config overclocks the CPU (`arm_freq=1750`, `over_voltage=2`, `force_turbo=1`). Circle starts at its own default clock, and `CCPUThrottle` can raise it.
- Bootloader EEPROM 2022-03-10. Original config: `BOOT_ORDER=0xf41` (SD, then USB), `DHCP_TIMEOUT=45000`.

## Audio: HifiBerry DAC+ADC (non-Pro), overlay `hifiberry-dacplusadc`
| Chip | I2C (bus 1) | Role |
|---|---|---|
| PCM5122 DAC | **0x4d** | **I2S clock master.** BCK/LRCK are outputs (reg 0x09=0x11). Its GPIO6 selects the 22.5792 MHz (44.1k) oscillator, GPIO3 the 24.576 MHz (48k) one, and GPIO4 drives the LED (reg 0x08=0x2c, reg 0x56=0x28 at 44.1k as dumped, 0x0c at 48k). MDT's Circle build runs at 48 kHz (`port/sample-rate.mk`; `zynadac.cpp` picks the oscillator, the dividers are the same at 512 fs). |
| PCM1863 ADC | 0x4a | I2S slave (reg 0x20=0x01) on the same BCK/LRCK. Inputs: ADC1 L/R = VIN1 (reg 0x06/0x07=0x41), 0 dB PGA. |

Running state (jackd, 44.1 kHz, S16_LE, 256 frames ×2): the DAC dividers give BCK = SCK/16 = **32·fs** (reg 0x20=0x0f) and LRCK = BCK/32 (reg 0x21=0x1f), format I2S 16-bit (reg 0x28=0x00).

**Consequences for Circle**:
- Use `CI2SSoundBaseDevice` with `bSlave = TRUE`.
- Write our own controller for the HifiBerry clock-master setup. Circle's `CPCM512xSoundController` assumes the Pi is master.
- Either keep the 32·fs/16-bit frame or reprogram the DAC to 64·fs/32-bit. The frame format must match what Circle's PCM block expects in slave mode. Check this in T2.3.

## Display: "ZynScreen 3.5 (v1)", overlay `piscreen2r`
- ILI9486, 480×320, rotation 270, BGR, on **SPI0 CE0 at 64 MHz**. `regwidth=16`, `buswidth=8`: every command and parameter is sent as a 16-bit word (piscreen-style 16-bit shift-register interface).
- DC = **GPIO24**, RESET = **GPIO25** (active low), backlight = **GPIO22** (active high).
- Init sequence: see `dumps/piscreen2r-notouch.dts` (`init = <...>`).
- A full frame is 300 KiB, about 38 ms at 64 MHz. Use dirty-rect flushing.

## Touch: ADS7846 (resistive)
- SPI0 **CE1**, 2 MHz, PENIRQ = **GPIO17** (pull-up, falling edge). The OS used `swapxy=1`, `xohms=100`, `pmax=255`.
- MDT already has `XPT2046_Touchscreen.cpp`. The XPT2046 is register compatible with the ADS7846.

## Encoders / switches: MCP23017 @ **0x20** (`MCP23017_ZynScreen_Zynaptik`, profile `v4_studio`)
- All 16 pins are inputs with pull-ups and interrupt-on-change (IOCON=0x22).
- INTA = wiringPi 2 = **BCM GPIO27**; INTB = wiringPi 7 = **BCM GPIO4**.
- Pin numbering below is MCP pin base 100: GPA0..7 = 100..107, GPB0..7 = 108..115.

| Encoder | A | B | Switch (push) |
|---|---|---|---|
| 1 | 102 (GPA2) | 101 (GPA1) | 100 (GPA0) |
| 2 | 105 (GPA5) | 104 (GPA4) | 103 (GPA3) |
| 3 | 110 (GPB2) | 109 (GPB1) | 108 (GPB0) |
| 4 | 113 (GPB5) | 112 (GPB4) | 111 (GPB3) |

Extra switches S1..S4: 106 (GPA6), 107 (GPA7), 114 (GPB6), 115 (GPB7).

## Zynaptik-2 (CV/Gate extension; ignore for the port)
- MCP23017 @ 0x21 (16× DIO, idle), ADS1115 @ 0x48 (4× AD), MCP4728 @ 0x60 (4× DA).

## MIDI
- DIN MIDI on **UART0 (PL011) GPIO14/15** (overlay `midi-uart0`, 31250 baud). Bluetooth was moved to the mini-UART.
- USB-C runs the dwc2 gadget (the OS exposed a "MIDI Gadget"). The USB-A ports are on the VL805 xHCI.
