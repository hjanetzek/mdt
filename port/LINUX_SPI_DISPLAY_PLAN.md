# The Teensy MDT display on the Linux build, from user space

Goal: the Linux build of MicroDexed-touch (`port/host`) drives the original
Teensy MDT display, an ILI9341 panel (320×240, SPI) with an FT6206 capacitive
touch controller (I2C 0x38, interrupt line), directly from user space, like the
Circle port does with its panel. First target: the Odroid N2 (Amlogic S922X,
"G12B") running postmarketOS with our kernel (nura-builds). Second target: a
Raspberry Pi.

The design is fixed (Circle as the model):

- MDT draws into the port's renderer `CILI9341Emulator`
  (`port/app/mdt/ili9341emu.h`), which keeps a dirty rectangle. Its canvas is
  480×320 today; it gets a 1:1 320×240 option.
- A pusher thread sends dirty rectangles to a panel driver (as Circle's
  `port/app/mdt/mdtdisplay.cpp` does for `port/hal/zynthian_v4/zynscreen.cpp`).
- The panel driver is an ILI9341 driver over spidev, with D/C and reset
  through the `/dev/gpiochipN` character device (GPIO uAPI v2, no libgpiod).
- An FT6206 reader over `/dev/i2c-N` feeds `host_touch_set()`
  (`port/host/core/hostdisplay.h`).
- A front-end mode without SDL video. Audio, MIDI and the control port stay as
  they are.

Not wanted: the kernel route (fbtft, or DRM `panel-mipi-dbi-spi` / tinydrm
plus SDL kmsdrm, plus `edt-ft5x06` for touch). It is named below only as a
comparison or fallback. Our kernel has `DRM_PANEL_MIPI_DBI=m` and
`TOUCHSCREEN_EDT_FT5X06=m` (the latter supports the FT6206), so the fallback
would need only a device-tree change.

This is all platform code (board drivers), so it goes in the port
(`port/host/linux`), not in MDT (CLAUDE.md). MDT itself doesn't change.

Marks: **[confirmed]** means read in the kernel sources or reported by the
nura-builds session from the running N2. **[unconfirmed]** means from memory,
or from a source I couldn't read. Hardkernel's wiki (wiki.odroid.com) and
magazine returned HTTP 403 to every fetch, so header details come from the
kernel's device tree and forum quotes instead.

## 1. OS and kernel (settled)

The N2 already runs postmarketOS with our MDT Alpine packages
(`port/packaging/alpine`). The nura-builds session (`run-zynthian-qt-cage`)
reported, **[confirmed]**:

- **Kernel:** `linux-postmarketos-amlogic-rt` 7.2.14 in nura-builds
  `aports/kernel/linux-postmarketos-amlogic-rt/`. It is pmaports'
  `device/testing/linux-postmarketos-amlogic` 7.2.14-r0 (pmaports 367abb3e17),
  plus PREEMPT_RT and 1000 Hz, set in `prepare()` with `scripts/config`.
  Source: mainline `linux-7.2.14.tar.xz` plus pmaports' patches 0001-0024, none
  of which touches the N2's dts. Config file:
  `config-postmarketos-amlogic.aarch64`.
- **Device package:** nura-builds `devices/device-odroid-n2/` (`deviceinfo`,
  `kernel-cmdline.conf`, `modules-initfs`) and `devices/u-boot-odroid-n2/`.
  The installed kernel subpackage is `device-odroid-n2-kernel-amlogic-rt`.
- **Config today:**

  | Option | Value |
  |---|---|
  | `SPI` | y |
  | `SPI_MESON_SPICC` | m |
  | `SPI_SPIDEV` | m |
  | `I2C_CHARDEV` | y |
  | `I2C_MESON` | y |
  | `GPIO_CDEV` | y |
  | `GPIO_CDEV_V1` | not set (fine: we use uAPI v2) |
  | `OF_OVERLAY` | y (`OF_CONFIGFS` absent) |
  | `DRM_MIPI_DBI`, `DRM_PANEL_MIPI_DBI` | m |
  | `TOUCHSCREEN_EDT_FT5X06` | m |
  | `FB_TFT` | not set |

  Nothing is missing for the user-space route. The modules load through their
  OF modaliases once the device tree has the nodes.
- **Boot:** U-Boot (`u-boot-odroid-n2`, on the SD card) reads
  `/boot/extlinux/extlinux.conf`. postmarketOS generates this file
  (`deviceinfo_generate_extlinux_config`) with `kernel /vmlinuz`,
  `fdt /meson-g12b-odroid-n2.dtb` and `initrd /initramfs`. The dtb is the
  plain N2 one (`amlogic/meson-g12b-odroid-n2.dtb`), copied to `/boot` and
  `/boot/dtbs/`.
- **Overlays are impractical:** the dtb is built without `-@` (no
  `__symbols__`), so U-Boot's `fdtoverlays` can't resolve `&spicc0`. Also,
  `extlinux.conf` is regenerated on every kernel upgrade, so a hand-added
  `FDTOVERLAYS` line wouldn't survive. **We patch the dts in the kernel
  package instead** (section 2.4). The alternative would be `DTC_FLAGS=-@`
  plus an overlay shipped by the device package.
- **Live DT:** `spi@13000` (spicc0), `spi@14000` (spifc) and `spi@15000`
  (spicc1) are disabled. `i2c@1c000` (i2c3) is enabled and carries the RTC
  (pcf8563 at 0x51, `/dev/i2c-0`). `i2c@1d000`, `1e000` and `1f000` are
  disabled. `/dev/i2c-1` is the HDMI DDC bus. Nothing in the kernel or our
  software uses the header pins, and nothing is wired to it yet (the user).

Other OSes, briefly: Hardkernel's Ubuntu uses the vendor 4.9 kernel, with its
own `config.ini` overlays (`spi0`, `i2c0`/`i2c1`), its own GPIO numbering, and
a SPICC driver with a `force64b` hack. Armbian (mainline) uses
`overlays=... param_spidev_spi_bus=0` in `armbianEnv.txt`
([Armbian overlays](https://docs.armbian.com/User-Guide_Armbian_overlays)).
Neither matters for us, except that the vendor kernel's bad SPI results
(section 7) don't transfer to mainline 7.2.

## 2. SPI on the 40-pin header

### 2.1 Pins [confirmed: N2 dts `gpio-line-names`, `meson-g12-common.dtsi` pin groups]

SPICC0, pin group `spicc0_x_pins` (MOSI, MISO, CLK) plus `spicc0_ss0_x_pins`:

| Signal | Header pin | SoC pad | periphs line offset | DT line name |
|---|---|---|---|---|
| MOSI | 19 | GPIOX_8 | 73 | `PIN_19` |
| MISO | 21 | GPIOX_9 | 74 | `PIN_21` |
| SCLK | 23 | GPIOX_11 | 76 | `PIN_23` |
| CS0 (SS0) | 24 | GPIOX_10 | 75 | `PIN_24` |

These are the same physical pins as the Pi's SPI0 (19 MOSI, 21 MISO, 23 SCLK,
24 CE0). Hyeonki Hong's upstream N2 dts patch (2020, not merged) used the same
pin numbers for spicc0
([patchwork](https://patchwork.kernel.org/comment/23429815/); its page was
blocked to me, so the pins are as the search result quoted).

### 2.2 The controller (`drivers/spi/spi-meson-spicc.c`, mainline)

[confirmed, from reading
[spi-meson-spicc.c](https://github.com/torvalds/linux/blob/master/drivers/spi/spi-meson-spicc.c)]

- **G12A data:** `max_speed_hz = 166666666`, `fifo_size = 15`,
  `has_enhance_clk_div`, `has_pclk`, `num_chipselect = 4`,
  `SPI_CONTROLLER_MUST_RX | MUST_TX` (full duplex, so the core supplies a dummy
  RX buffer), `use_gpio_descriptors = true` (`cs-gpios` works). Supported
  `bits_per_word`: 8, 16, 24, 32 and 64. A transfer's length must be a
  multiple of the word size.
- **Clock:** the pclk is `spicc0_sclk`, a mux (xtal, clk81, fclk_div2 at
  1 GHz, div3, div4, div5, div7) followed by a 6-bit divider
  (`drivers/clk/meson/g12a.c`). The controller then divides by 2·(N+1)
  (enhanced divider) or by 4·2^N. So most target rates are reachable (e.g.
  1000/10/2 = 50 MHz, 1000/12/2 = 41.7 MHz). The rate is set per transfer
  (`clk_set_rate(xfer->speed_hz)`). [Which divider the clock framework picks
  for a given request: unconfirmed; read it back from
  `/sys/kernel/debug/clk/clk_summary` on the board.]
- **PIO (8/16/24/32-bit words):** one FIFO burst of at most 15 words, then a
  transfer-complete interrupt, which refills the FIFO for the next burst. With
  8-bit words that is one interrupt per 15 bytes; with 32-bit words, one per
  60 bytes. The native SS is under burst control (`SSCTL = 0`), so it can
  toggle between bursts. Use `cs-gpios`, which the SPI core holds for the
  whole message. On PREEMPT_RT the handler is a thread, so each burst costs a
  thread wake-up. This is the "PIO overhead" that made SPI LCDs slow on
  Amlogic boards with the vendor kernel
  ([CoreELEC: 8 fps on a C4, 31-32 fps at 72 MHz after Hardkernel's fix](https://discourse.coreelec.org/t/hardware-gpio-improvements-spi-performance/13338)).
- **DMA (64-bit words):** added in mainline **6.16**, by Xianwei Zhao, commit
  18197e98353d ([v2 patch](https://lkml.rescloud.iu.edu/2504.1/09228.html),
  [LWN](https://lwn.net/Articles/1016807/)). I checked the tags: v6.15 has no
  DMA, v6.16 has it, so our 7.2 has it. With `bits_per_word == 64` the
  controller's own DMA engine moves the data. One "SPI burst" covers up to
  `8 × 0xffff` words (about 4 MB), so a full frame (153,600 bytes) is one
  burst with one completion interrupt. Restrictions: a transfer of fewer than
  16 bytes returns `-EINVAL` (there is no PIO fallback), and the length must
  be a multiple of 8.
- **Byte order:** PIO packs `bytes_per_word` bytes little-endian into the TX
  register (`meson_spicc_pull_data()`), and the controller shifts the word
  out MSB first. Consequences:
  - With 16-bit words, a host-order `uint16_t` RGB565 buffer goes out right
    (high byte first), with no swap.
  - With 8-bit words, the buffer needs big-endian pixels.
  - With 32-bit words, the two pixels of each word swap.
  - With 64-bit DMA words, presumably the order within the 64-bit word
    reverses: pack four pixels `p0..p3` as
    `(p0 << 48) | (p1 << 32) | (p2 << 16) | p3`. [Unconfirmed: verify with a
    test pattern; the driver has a `byteorder` option to correct it.]
- **Transfer size:** the driver sets no `max_transfer_size`. The limit is
  spidev's `bufsiz`, a module parameter (default 4096) that caps the *total*
  TX of one `SPI_IOC_MESSAGE`
  ([spidev.c](https://github.com/torvalds/linux/blob/master/drivers/spi/spidev.c)).
  Raise it with `options spidev bufsiz=262144` in `/etc/modprobe.d/` (a
  module, so modprobe applies it), so a full frame fits one ioctl. Without it,
  the driver splits into 4096-byte chunks (works, but costs about 38 ioctls
  per full frame and CS toggles between them).
- **Known problems:**
  - The vendor-kernel PIO slowness (above) and the vendor `force64b`
    parameter are irrelevant on 7.2.
  - Radxa (G12A) users found the spidev overlay's 10 MHz default too slow
    ([Radxa forum](https://forum.radxa.com/t/is-there-a-way-to-increase-spi-clock-speed/8897)).
    Our DT sets `spi-max-frequency`, and every transfer sets `speed_hz`.
  - The DMA path's -EINVAL for short transfers. Commands and parameters use
    8-bit PIO transfers anyway.
  - The ILI9341 is write-only for us, so MISO may stay unconnected.
    `MUST_RX` only means a dummy RX buffer in the kernel.

### 2.3 spidev in the device tree

Mainline spidev refuses a bare `compatible = "spidev"` and only binds listed
compatibles, or a device with `driver_override = "spidev"`
([spidev.c](https://github.com/torvalds/linux/blob/master/drivers/spi/spidev.c),
`spidev_dt_ids`: `rohm,dh2228fv`, `lineartechnology,ltc2488`,
`semtech,sx1301`, `silabs,si3210`, ...). Options:

1. **`compatible = "rohm,dh2228fv"`** (recommended for now): the
   long-standing, if unofficial, choice. spidev autoloads through its modalias
   and `/dev/spidev0.0` appears. No glue is needed. The dts comment says what
   is really there.
2. **`compatible = "ilitek,ili9341"` plus `driver_override`:** an honest
   description of the hardware. A udev rule writes `spidev` to
   `/sys/bus/spi/devices/spi0.0/driver_override` and binds it. This only
   works as long as `DRM_PANEL_ILITEK_ILI9341` stays off. It needs more moving
   parts.
3. **Our own compatible (e.g. `"mdt,ili9341-userspace"`) plus a one-line
   pmaports patch** adding it to `spidev_dt_ids`. This is clean, but it is one
   more patch to carry.

The bus number: `spicc0` becomes the first SPI controller, so the device is
`/dev/spidev0.0` (`spifc` and `spicc1` stay disabled). [Unconfirmed until
booted: dynamic numbering. An alias `spi0 = &spicc0;` pins it.]

### 2.4 The proposed dts patch (kernel package, nura-builds)

The patch goes in `meson-g12b-odroid-n2.dtsi`. N2 and N2+ share it: the N2+
dts includes the dtsi **[confirmed]**, and the header is the same.

```dts
/ {
	aliases {
		spi0 = &spicc0;
		i2c2 = &i2c2;		/* header pins 3/5: /dev/i2c-2 */
		i2c3 = &i2c3;		/* RTC, header pins 27/28: /dev/i2c-3 */
	};
};

/* header SPI: MOSI 19, MISO 21, SCLK 23, CS 24 (as a GPIO, held per message) */
&spicc0 {
	status = "okay";
	pinctrl-names = "default";
	pinctrl-0 = <&spicc0_x_pins>;
	cs-gpios = <&gpio GPIOX_10 GPIO_ACTIVE_LOW>;

	/* an ILI9341 panel, driven from user space through spidev */
	display@0 {
		compatible = "rohm,dh2228fv";
		reg = <0>;
		spi-max-frequency = <50000000>;
	};
};

/* header I2C: SDA 3, SCL 5 (FT6206 touch, read from user space) */
&i2c2 {
	status = "okay";
	pinctrl-names = "default";
	pinctrl-0 = <&i2c2_sda_x_pins>, <&i2c2_sck_x_pins>;
	clock-frequency = <400000>;
};
```

The touch controller gets no DT node. An `edt-ft5x06` node would claim it for
the kernel's input driver, which is the fallback route.

The i2c aliases change the RTC's bus from `/dev/i2c-0` to `/dev/i2c-3`. That
is harmless, because hwclock uses `/dev/rtc0`, but check that nothing in
nura-builds hard-codes `i2c-0`. Without the aliases, the new bus could take
number 0 or 1 depending on probe order, so the touch reader also finds the bus
by its device-tree node (section 5).

Optionally, `DTC_FLAGS=-@` in the kernel package, so later header experiments
can use overlays.

### 2.5 Throughput and frame rate

A full frame is 320 × 240 × 2 = 153,600 bytes = 1,228,800 bits.

| SPI clock | Wire time, full frame | DMA (64-bit), estimate | PIO 32-bit, estimate | PIO 8-bit, estimate |
|---|---|---|---|---|
| 40 MHz | 30.7 ms | ~30 fps | ~12-17 fps | ~4-8 fps |
| 50 MHz | 24.6 ms | ~38 fps | ~14-19 fps | ~5-8 fps |
| 62.5 MHz (overclocks the panel) | 19.7 ms | ~45 fps | — | — |

- **DMA:** wire time plus about 1 ms for setup: about 6 small ioctls
  (CASET, PASET, RAMWR with D/C toggles), the DMA map, and one interrupt.
  Practically, the panel and the wiring set the limit, not the SoC. The
  ILI9341's specified write cycle is 100 ns (10 MHz), but these panels
  typically run at 40-60 MHz. MDT on the Teensy drives this panel at 50 MHz
  (`ILI9341_SPICLOCK 50000000` in `display/ILI9341_t3n.h`), so 50 MHz with
  short wires is the target and 40 MHz is the safe default.
- **PIO:** 60 bytes (12 µs at 40 MHz) per burst, plus a 10-25 µs gap per
  burst (an interrupt thread wake-up on RT). That means about 2,600 wake-ups
  per frame. These are estimates; measure them with the driver's stats.
- **Partial updates** (typical MDT redraws), at 40 MHz with DMA:

  | Update | Size | Time |
  |---|---|---|
  | One text line, 320 × 17 | 10.9 KB | 2.2 ms |
  | A 100 × 40 parameter widget | 8 KB | 1.6 ms |
  | A meter bar, 20 × 100 | 4 KB | 0.8 ms |
  | Window setup | — | ~0.1 ms |

  All of these fit easily under the pusher's 50 Hz cap (20 ms, as in Circle).
  A page change (full redraw) takes one or two pusher periods: comparable to
  the Teensy, which uses the same wire speed.
- **Caveat:** the emulator keeps *one* bounding dirty rectangle. Two small
  changes in opposite corners become a near-full frame. Fix this, if it shows
  up, in the pusher (step 7): keep a shadow copy of what the panel shows and
  send only the changed row spans inside the dirty rectangle, merging spans
  with small gaps, as fbcp-ili9341 does
  ([juj/fbcp-ili9341](https://github.com/juj/fbcp-ili9341)).

## 3. GPIO

### 3.1 Chips and lines on the N2 (mainline) [confirmed: pinctrl-meson-g12a.c, dt-bindings/gpio/meson-g12a-gpio.h, N2 dts]

- Two chips: `periphs-banks` (banks Z, H, BOOT, C, A, X: 85 lines) and
  `aobus-banks` (AO, E). They appear as `/dev/gpiochip0` and `/dev/gpiochip1`;
  which is which is not guaranteed, so open the chip by **label** through
  `GPIO_GET_CHIPINFO_IOCTL`. sysfs shows no label, as the nura-builds session
  saw. The label is only in the ioctl.
- Line offset = the dt-binding number: GPIOA_n = 49 + n and GPIOX_n = 65 + n.
- The N2 dts names the header lines `PIN_<n>`. The driver can find a line by
  **name** (`GPIO_V2_GET_LINEINFO_IOCTL` over all lines of all chips), so the
  options can say `dc=PIN_22` on the N2 and `dc=GPIO25` on the Pi.
- Vendor 4.9 kernels number GPIOs globally (sysfs export numbers; GPIOX_0 =
  476 or so, [unconfirmed]). That doesn't matter here.

### 3.2 Pin choice

The choice is **PiTFT-compatible**: the same physical pins as Adafruit's 2.8"
PiTFT capacitive HAT on a Pi, so one wiring (or the HAT itself) fits both
boards. [The PiTFT assignment is from memory: D/C GPIO25, CS CE0, backlight
GPIO18, touch IRQ GPIO24. Unconfirmed.]

| Function | Header pin | N2 pad | N2 offset (periphs) | N2 line name | Pi (BCM) |
|---|---|---|---|---|---|
| D/C | 22 | GPIOX_2 | 67 | `PIN_22` | GPIO25 |
| Touch INT (input, falling edge) | 18 | GPIOX_1 | 66 | `PIN_18` | GPIO24 |
| Reset (optional) | 16 | GPIOX_0 | 65 | `PIN_16` | GPIO23 |
| Backlight (optional) | 12 | GPIOX_16 | 81 | `PIN_12` | GPIO18 |
| SPI CS (DT `cs-gpios`) | 24 | GPIOX_10 | 75 | `PIN_24` | GPIO8 (CE0) |

- **Reset:** optional, because the driver also sends a software reset
  (`0x01`). The PiTFT has no reset line.
- **Touch INT:** optional too. Without it the reader polls (section 4).
  Mainline meson's GPIO interrupt controller has 8 channels and, on G12, no
  both-edges trigger [unconfirmed for G12B; falling edge is all we need].
- **Voltage:** the N2 header's GPIOs are 3.3 V. Only the ADC inputs (pins 37,
  40) are 1.8 V. A search result quoted the ODROID magazine: "the voltage at
  GPIO pins on ODROID-N2 are all 3.3V" (the page itself returned 403 to me).
  The ILI9341 and FT6206 modules use 3.3 V logic, so **no level shifting**.

## 4. I2C on the header

- **Buses:** two on the header (forum quote of the magazine; the pin groups
  are confirmed in the kernel):
  - pins 3 (SDA) and 5 (SCL): GPIOX_17/18, `i2c2_sda_x`/`i2c2_sck_x`,
    controller `i2c@1d000` (i2c2), disabled today;
  - pins 27 (SDA) and 28 (SCL): GPIOA_14/15, `i2c3_*_a`, `i2c@1c000`
    (i2c3), enabled today with the RTC, at the default 100 kHz (no
    `clock-frequency`).
- **Recommendation: i2c2 on pins 3/5** (the dts patch above, 400 kHz, as MDT
  sets with `Wire.setClock (400000)`). These are the Pi's I2C1 pins and the
  PiTFT's touch bus. The no-DT-change alternative is i2c3 on pins 27/28: it
  works today on `/dev/i2c-0`, shared with the RTC at 0x51 (no address
  conflict), at 100 kHz. A touch read (address, register, 7 bytes) takes about
  1 ms at 100 kHz, which is fine too. On the Pi, pins 27/28 are the HAT EEPROM
  bus, hence 3/5 as the common choice.
- **Pull-ups:** the RTC bus (pins 27/28) has on-board pull-ups, because the
  RTC works. Pins 3/5 very likely do too (Hardkernel boards put 2.2-4.7 kΩ on
  the header I2C) [unconfirmed]. Most FT6206 breakouts carry their own pull-ups
  as well [unconfirmed for our module]. Measure with a meter (SDA/SCL to
  3.3 V, board powered, nothing attached), or just try `i2cdetect -y 2`.
- **Device file:** `/dev/i2c-2` with the aliases. `I2C_CHARDEV=y`, so no
  module is needed.
- **FT6206 protocol:** the same as MDT's `display/Adafruit_FT6206.cpp`:
  - write register 0x02, then read 0x02..0x08: TD_STATUS, then P1_XH, P1_XL,
    P1_YH, P1_YL. Bits 7:6 of XH are the event (0 down, 1 up, 2 contact).
  - Chip ID 0x11 (FT6206) or 0x64 (FT6236) at register 0xA8; vendor 0x11 at
    0xA3; threshold at 0x80 (MDT writes 40).
  - Raw coordinates are portrait (240 × 320). MDT maps them per
    `configuration.sys.touch_rotation` (`touch.cpp`):
    - 0 (default): `x = 320 - p.y, y = p.x`
    - 1: `x = p.y, y = 240 - p.x`

## 5. Wiring guide (ILI9341 + FT6206 module to the N2 header)

Nothing is connected to the N2's header yet, so this table is the wiring to
use. Wire with the N2 **powered off**. Pin 1 is the square pad, the one
nearest the board corner.

**How sure the pins are:**

- **[dts]**: the signal pins, verified against the mainline N2 device tree.
  Its `gpio-line-names` give each pad's header pin (`"PIN_19", /* GPIOX_8 */`),
  and the SoC pin groups give the SPI and I2C functions.
- **[pwr]**: the power and ground pins, *not* verified against Hardkernel's
  pinout table (wiki.odroid.com answered 403). Hardkernel's product page lists
  2 × 5 V, 2 × 3.3 V, 1 × 1.8 V and 8 × GND on the header, the same counts as
  the Pi's layout (5 V on 2 and 4; 3.3 V on 1 and 17; GND on 6, 9, 14, 20, 25,
  30, 34, 39), whose signal pins the N2 follows (I2C 3/5, SPI 19/21/23/24).
  The 1.8 V pin replaces a Pi GPIO in the ADC corner (pins 37-40) [where
  exactly is unverified]. **Before connecting power, measure** pin 1 (3.3 V),
  pin 2 (5 V) and pin 6 (GND) with a meter, with the N2 on and nothing
  attached.

### 5.1 The module

The MDT display is an ILI9341 panel with an FT6206 (or FT6236) capacitive
touch controller on one board. Two kinds are common (which one: open
question 1).

**(a) The red 2.8"/3.2" SPI modules with capacitive touch** (LCDwiki style).
Their pin row:

- VCC, GND, CS, RESET, DC/RS, SDI(MOSI), SCK, LED, SDO(MISO);
- on the touch part: CTP_SCL, CTP_RST, CTP_SDA, CTP_INT.

On these modules:

- VCC feeds an on-board 3.3 V LDO (a 662K or similar). Jumper/pad J1 bridges
  it for a pure 3.3 V supply. **With J1 open, VCC = 5 V** is the normal case.
  With J1 closed, VCC must be 3.3 V: 5 V would reach the panel and touch
  logic.
- LED drives the backlight through a transistor: high = on.
- The logic pins are 3.3 V (no level shifter).

[The typical layout; check the silkscreen and the J1 state on our module.]

**(b) Adafruit 2.8" capacitive breakout (#2090):**

- Vin (3-5 V, into an LDO), 3Vo (the 3.3 V output), GND;
- CS, D/C, MOSI, CLK, MISO, RST, Lite (the backlight transistor, pulled on);
- SDA, SCL, IRQ (touch).

It has a level shifter on the SPI inputs, which works with 3.3 V signals.
[From memory, unconfirmed.]

### 5.2 Pin by pin

| Module pin (a) / (b) | N2 header pin | N2 name | Function on the N2 | Verified | Notes |
|---|---|---|---|---|---|
| VCC / Vin | **2** (5 V); alternative 4 | 5 V | supply into the module's LDO | [pwr] | Use 5 V when the module has an LDO (J1 open, or Adafruit Vin). This keeps the backlight current off the N2's 3.3 V rail. |
| (VCC on a 3.3 V-only module, J1 closed) | **1** (3.3 V); alternative 17 | 3.3 V | direct 3.3 V supply | [pwr] | Only without an LDO. Then the backlight current comes from the N2's 3.3 V rail, whose budget is undocumented [unconfirmed]. |
| GND / GND | **6**; also 9, 14, 20 or 25 | GND | ground | [pwr] | Use two ground wires: pin 6 beside the power, and pin 25 (the odd row, just after SCK on 23) or pin 20 (opposite 19) beside the SPI wires. |
| CS / CS | **24** | GPIOX_10 | SPI CS, as `cs-gpios` of spicc0 | [dts] `PIN_24` | Active low, held by the SPI core for a whole message. |
| RESET / RST | **16** | GPIOX_0 | GPIO output (`reset=PIN_16`) | [dts] `PIN_16` | Optional: without it, tie to 3.3 V (pin 1/17) and the driver sends a software reset. Some modules have an RC reset; don't leave it floating if not. |
| DC/RS / D/C | **22** | GPIOX_2 | GPIO output (`dc=PIN_22`) | [dts] `PIN_22` | Low = command, high = data. |
| SDI(MOSI) / MOSI | **19** | GPIOX_8 | spicc0 MOSI | [dts] `PIN_19` | |
| SCK / CLK | **23** | GPIOX_11 | spicc0 SCLK | [dts] `PIN_23` | The fastest signal: keep it short. |
| SDO(MISO) / MISO | **21** | GPIOX_9 | spicc0 MISO | [dts] `PIN_21` | Optional (we only write). Leave it unconnected if the module's touch or SD card shares SDO. |
| LED / Lite | **1** or **17** (3.3 V): always on; or **12**: switchable | 3.3 V, or GPIOX_16 | backlight enable | [pwr] / [dts] `PIN_12` | (a): LED is a transistor input, a few mA, so a GPIO can drive it. (b): Lite is pulled on; pin 12 pulls it off. If the LED pin goes directly to the LEDs through a resistor (measure: tens of ohms to VCC), **don't** use a GPIO: tie it to 3.3 V. Backlight current: about 50-100 mA (4 white LEDs) [typical, unconfirmed]. |
| CTP_SDA / SDA | **3** | GPIOX_17 | i2c2 SDA | [dts] `PIN_3` | 3.3 V open drain. Pull-ups: see below. |
| CTP_SCL / SCL | **5** | GPIOX_18 | i2c2 SCL | [dts] `PIN_5` | |
| CTP_INT / IRQ | **18** | GPIOX_1 | GPIO input, falling edge (`int=PIN_18`) | [dts] `PIN_18` | Optional: the reader polls without it. The FT6206 drives INT low on touch, at 3.3 V logic. |
| CTP_RST / (none) | **1** or **17** (3.3 V) | 3.3 V | touch reset held inactive | [pwr] | Active low. If the module pulls it up on board, it may stay open. A spare GPIO would allow a hard touch reset, but it isn't needed. |
| (SD card pins, if present) | — | — | not connected | | MDT uses the N2's own storage. |

Header pins in use: 1 or 17, 2, 3, 5, 6, 12 (optional), 16 (optional), 18
(optional), 19, 21 (optional), 22, 23, 24, plus extra grounds. They are the
same physical pins as Adafruit's PiTFT on a Pi (section 3.2), so the same
cable works on the Pi.

### 5.3 Levels, power, pull-ups

- **Logic levels:** all the N2 header signals used here are 3.3 V (Hardkernel:
  everything is 3.3 V except the 1.8 V ADC inputs, pins 37/40, and their
  1.8 V reference [pin positions unverified]). The ILI9341 and FT6206 sides
  run at 3.3 V from the module's LDO, or from the N2's 3.3 V on a J1-closed
  module. **No level shifter.**
  - Never feed the module's logic 5 V: a J1-closed module on 5 V.
  - Never connect a 5 V-pulled-up I2C to the N2.
- **Power budget:**
  - logic: a few mA;
  - FT6206: about 5 mA;
  - backlight: 50-100 mA.
  - From 5 V (pin 2) that is no concern: the N2 runs from a 12 V supply with
    a large 5 V regulator.
  - From the 3.3 V pins it is probably fine, but undocumented: Hardkernel
    gives no current limit that I could read [unconfirmed].
- **I2C pull-ups:**
  - The FT6206 bus needs pull-ups to **3.3 V**: on the N2 side (pins 3/5),
    the module side, or both. 2.2-10 kΩ in parallel is fine at 400 kHz.
  - The N2 very likely has on-board pull-ups on pins 3/5 [unconfirmed].
  - Most cap-touch modules and the Adafruit breakout have 10 kΩ pull-ups
    on SDA/SCL [unconfirmed].
  - Check with the N2 off and the module disconnected: the resistance from
    pin 3 to pin 1 and from pin 5 to pin 1. Less than about 10 kΩ means
    they're there.
  - If neither side has them, add 4.7 kΩ from SDA and SCL to 3.3 V.
- **Wires:** at most about 10 cm for 40-50 MHz SCK, with a ground wire beside
  SCK. If the picture shows sparkles or a wrong colour, lower `hz=` first
  (e.g. 27 MHz).

### 5.4 Check list: what enables these pins

| Header pins | Enabled by | Result |
|---|---|---|
| 19, 21, 23 (MOSI, MISO, SCLK) | `&spicc0 { status = "okay"; pinctrl-0 = <&spicc0_x_pins>; }` (dts patch, section 2.4): muxes GPIOX_8/9/11 to SPICC0 | `spi@13000` is probed; `spi-meson-spicc` loads |
| 24 (CS) | `cs-gpios = <&gpio GPIOX_10 GPIO_ACTIVE_LOW>` in `&spicc0`: GPIOX_10 stays a GPIO owned by the SPI core | CS held per message |
| — | the child `display@0 { compatible = "rohm,dh2228fv"; reg = <0>; spi-max-frequency = <50000000>; }` | `spidev` loads; `/dev/spidev0.0` |
| 3, 5 (SDA, SCL) | `&i2c2 { status = "okay"; pinctrl-0 = <&i2c2_sda_x_pins>, <&i2c2_sck_x_pins>; clock-frequency = <400000>; }`: muxes GPIOX_17/18 to I2C2 | `/dev/i2c-2` (with the alias `i2c2 = &i2c2`) |
| 22, 16, 18, 12 (D/C, RST, INT, BL) | nothing: plain GPIOs of `periphs-banks`, not claimed by any DT node (the nura-builds session: no header pin is used) | lines `PIN_22`, `PIN_16`, `PIN_18` and `PIN_12` free for MDT |
| (alternative 27, 28) | already enabled: `&i2c3` with the RTC | `/dev/i2c-0` today (`/dev/i2c-3` with the aliases) |

After booting the patched kernel:

1. `ls -l /dev/spidev0.0 /dev/i2c-2 /dev/gpiochip*`. The group and mode come
   from the udev rule.
2. `dmesg | grep -i -e spi -e i2c`: no "buggy DT" or "probe failed" lines.
3. `cat /sys/kernel/debug/pinctrl/*periphs*/pinmux-pins | grep -e GPIOX_8
   -e GPIOX_9 -e GPIOX_11 -e GPIOX_17 -e GPIOX_18`: these show the spicc0
   and i2c2 functions. GPIOX_0, 1, 2, 10 and 16 show as GPIOs or unclaimed.
4. `apk add libgpiod` (only for checking): `gpioinfo` lists `PIN_22` and
   the others as unused (GPIOX_10 is used by "spi0 CS"); `gpioset` toggles
   one, to check against a meter.
5. With the module connected: `i2cdetect -y 2` shows `38`; `i2cget -y 2 0x38
   0xa8` returns `0x11` (FT6206) or `0x64` (FT6236).
6. `spidev_test -D /dev/spidev0.0 -s 40000000 -b 8 -l` (optional loopback,
   with a wire from 19 to 21 and the module disconnected) checks the
   controller.
7. Then `mdt --display spi:... --touch i2c:...` (section 9).

## 6. Permissions

**[confirmed by the nura-builds session]:**

- On the N2, `/dev/i2c-*` and `/dev/gpiochip*` are `crw------- root:root`.
  No spidev exists yet.
- postmarketOS/Alpine have no `spi`, `i2c` or `gpio` group, and the only udev
  rule is `60-gpiochip.rules` (USB gpiochip symlinks).
- The MDT user is in `wheel`, `audio`, `netdev` and `plugdev`.

Add to `port/packaging/alpine/90-microdexed-touch.rules`, in the style of the
existing hidraw line:

```
# the MDT display and touch on the board header (port/LINUX_SPI_DISPLAY_PLAN.md):
# spidev, i2c-dev and the GPIO chips for the audio group and the seat's user
SUBSYSTEM=="spidev", MODE="0660", GROUP="audio", TAG+="uaccess"
SUBSYSTEM=="i2c-dev", MODE="0660", GROUP="audio", TAG+="uaccess"
SUBSYSTEM=="gpio", KERNEL=="gpiochip*", MODE="0660", GROUP="audio", TAG+="uaccess"
```

Plus `/etc/modprobe.d/microdexed-touch.conf` with
`options spidev bufsiz=262144`.

This is broad: every gpiochip and i2c bus goes to `audio`, which is acceptable
on a dedicated device. The narrower alternative is dedicated `spi`, `i2c` and
`gpio` groups, as on Raspberry Pi OS (open question). On Raspberry Pi OS the
devices already belong to `spi`, `i2c` and `gpio`, and the user is in them by
default [from memory].

## 7. Prior art

- **No N2-specific user-space ILI9341/FT6206 driver** turned up.
  Hardkernel's material uses the Python `spidev`, WiringPi-odroid and
  `spidev_test` (forum: a loopback on pins 19/21 for testing) [the wiki's SPI
  page wasn't readable]. Their display offerings are fbtft/vendor-kernel
  based.
- **The vendor kernel's PIO SPI is slow:**
  - CoreELEC forum, C4 (same SPICC): 8 fps for Adafruit's `bounce.py`; a
    higher clock didn't help (the PIO bound); Hardkernel's patch brought
    31-32 fps at 72 MHz
    ([thread](https://discourse.coreelec.org/t/hardware-gpio-improvements-spi-performance/13338)).
  - Radxa Zero (G12A), mainline: too slow at the 10 MHz overlay default
    ([forum](https://forum.radxa.com/t/is-there-a-way-to-increase-spi-clock-speed/8897)).
  - Armbian users report ILI9341 at 48 MHz and 25 fps on other boards
    ([1](https://forum.armbian.com/topic/16643-panfrost-on-ili9341-screen/)).
  - Mainline 6.16+ DMA makes these numbers obsolete in principle, but I found
    no published frame-rate results with the new DMA path. It was tested by
    loopback only: `spi_test -b 64` on G12A, C3 and T7.
- **On the Pi:** juj's fbcp-ili9341 (bare register access, about 60 fps by
  sending only the changed pixels), Adafruit's Python/Blinka drivers and the
  `fbtft` `fb_ili9341`. Our design is closest to fbcp-ili9341's diffing, but
  over spidev.
- **Kernel fallback, for comparison:** DT `panel-mipi-dbi-spi` (with an
  ILI9341 init firmware file) plus `edt-ft5x06` gives a DRM device and an
  evdev touch, both already built as modules. MDT would then use SDL kmsdrm,
  as on the N2's HDMI today. This is the plan B if spidev turns out
  unworkable.

## 8. Raspberry Pi (the second target): what differs

| | Odroid N2 (mainline 7.2) | Raspberry Pi 4 (RPi kernel) [from memory] |
|---|---|---|
| SPI enable | dts patch (section 2.4) | `dtparam=spi=on` in `config.txt` |
| spidev | `/dev/spidev0.0` | `/dev/spidev0.0` (CE0), `/dev/spidev0.1` |
| SPI clock | pclk/2/(N+1), flexible | core clock (Pi 4: 500 MHz if fixed) / even divider: 50, 62.5, 41.7 MHz. Set `core_freq_min=500` or the rate moves with scaling. |
| Word sizes | 8 (PIO), 16, 32 (PIO), 64 (DMA) | 8 only (bcm2835-spi); DMA for transfers > 96 bytes |
| Pixel byte order | 64-bit packing, or 16-bit words in host order | 8-bit words: big-endian buffer |
| spidev `bufsiz` | 4096 default, raise it | 4096 default (`spidev.bufsiz=` on `cmdline.txt`) |
| GPIO chip | label `periphs-banks`, lines `PIN_<n>` | label `pinctrl-bcm2711` (Pi 4; `pinctrl-bcm2835` up to Pi 3; `pinctrl-rp1` on Pi 5), lines `GPIO<n>` |
| I2C | `/dev/i2c-2` (pins 3/5, dts patch) | `/dev/i2c-1` (`dtparam=i2c_arm=on`), 1.8 kΩ on board |
| Groups | none (udev rule) | `spi`, `i2c`, `gpio` |

So the driver's options take a device path, line names (or `chip:offset`), and
`bpw=auto|8|16|64`. With `auto`, it tries 64 (DMA), then falls back to 16, then
8, at the first `-EINVAL`.

On a Pi with the Zynthian V4 board, SPI0 CE0 and GPIO 24/25/22 belong to the
Zynthian's ILI9486 (`port/hal/zynthian_v4/zynscreen.cpp`), so the MDT display
can't share them. That is only relevant if both are attached.

postmarketOS on the Pi (mainline) would need its own dts change, like the N2.

## 9. Recommended setup for the N2

1. In nura-builds' kernel package: the dts patch from section 2.4 (spicc0
   with a spidev child `rohm,dh2228fv` at 50 MHz and `cs-gpios`, i2c2 at
   400 kHz on pins 3/5, the aliases), optionally `DTC_FLAGS=-@`. Nothing
   changes in the kernel config.
2. In the MDT package: the udev rules and the modprobe option from section 6.
3. Wire the display as in section 5 (PiTFT-compatible pins).
4. Check:
   - `ls /dev/spidev0.0 /dev/i2c-2`;
   - `i2cdetect -y 2` shows 0x38;
   - the clock in `/sys/kernel/debug/clk/clk_summary` (`spicc0_sclk`) during
     a transfer.
5. Run, for example: `mdt --display spi:/dev/spidev0.0,dc=PIN_22,reset=PIN_16,hz=50000000 --touch i2c:/dev/i2c-2,int=PIN_18`.
   `microdexed-touch.sh` can read the same options from the environment
   (`MDT_DISPLAY`, `MDT_TOUCH`).

## 10. Implementation steps

The order follows CLAUDE.md: desktop build and `tests/host` first, then the N2
hardware. Commit per milestone, split by kind.

1. **Canvas option (port renderer)**, in `port/app/mdt/ili9341emu.h/.cpp`:
   - The native size becomes runtime:
     `static void SetNativeSize (unsigned nWidth, unsigned nHeight)` (480×320
     or 320×240, before the first `Get()`), with `GetNativeWidth()` and
     `GetNativeHeight()`. The static buffer stays at the maximum, 480×320.
   - At 1:1, `DrawChar()` returns FALSE, so MDT draws its own bitmap font:
     the exact Teensy look. `DrawLine()` and `DrawCircle()` draw at scale 1;
     check that they match Adafruit GFX's pixels, or skip them at 1:1 if MDT's
     hooks allow (`ILI9341_t3n.cpp` calls them under `MDT_CIRCLE`; avoid an
     MDT change unless needed).
   - Replace the uses of `NativeWidth`/`NativeHeight` in
     `port/host/core/hostdisplay.cpp`, `port/host/core/hostcontrol.cpp`
     (screenshot), `port/host/linux/hostwindow.cpp`,
     `port/android/androidwindow.cpp` and `port/app/mdt/kernel.cpp`.
     `port/app/mdt/mdtdisplay.cpp` gets a runtime check instead of the
     `static_assert`. Circle and Android stay at 480×320.
   - Option: `--canvas 480x320|320x240`, defaulting to 320x240 with
     `--display spi`. It is useful in the SDL window too, for checking the
     Teensy look.
2. **GPIO lines**, `port/host/linux/gpioline.h/.cpp`: GPIO uAPI v2 through
   `<linux/gpio.h>`.
   - `CGPIOLine::Open (const char *pSpec, bool bOutput, ...)`. The spec is
     `NAME` (line name, searched on all chips), `CHIP:OFFSET` or
     `LABEL:OFFSET`.
   - Uses `GPIO_V2_GET_LINE_IOCTL`, `GPIO_V2_LINE_SET_VALUES_IOCTL` and edge
     events (`GPIO_V2_LINE_FLAG_EDGE_FALLING`, `read()` of
     `gpio_v2_line_event`).
3. **Panel driver**, `port/host/linux/spipanel.h/.cpp`, `CSPIPanel`:
   - Opens spidev (mode 0, `speed_hz`, `bits_per_word` per transfer) and the
     D/C, reset and backlight lines.
   - `Initialize()`: the reset pulse, then the ILI9341 init sequence. Take it
     from `ILI9341_t3n::begin()` (the `init_commands` table in MDT's
     `display/ILI9341_t3n.cpp`): the same register values as on the Teensy.
     Then MADCTL landscape (`0x28` with BGR; `rotate=180` gives `0xE8`
     [check against the panel]), `0x3A 0x55`, sleep out, display on.
   - `SetWindow()`, `WritePixels (const uint16_t *, n)`, `SetInverted()`,
     `SetDisplayOn()`, `SetBrightness()` (VMCTR2 0xC7, as
     `ILI9341_t3n::brightness()` does).
   - Packing per `bpw`: 64 (DMA, with `byteorder` swap options), 16 or 8.
     Chunks up to `bufsiz` (read from `/sys/module/spidev/parameters/bufsiz`).
   - A transport interface (`ISPITransport`: `Command()`, `Data()`), so tests
     can swap the spidev and GPIO side for a simulator (step 8).
4. **Pusher**, `port/host/linux/spidisplay.h/.cpp`, `CSPIDisplay`: a
   `std::thread` at normal priority (the audio threads are RT).
   - Every 20 ms at most (Circle's `MinIntervalUs`), it calls
     `GetDirtyRect()`, which is thread safe.
   - With 64-bit words, it aligns x0 down and x1 up to multiples of 4 pixels,
     so the length is a multiple of 8 bytes. 320 is divisible by 4, so this
     stays on the panel. Rectangles of under 16 bytes go 16-bit.
   - It copies the rows into the TX buffer in panel byte order and sends them.
   - It mirrors `IsDisplayOn()`, `IsInverted()` and `GetBrightness()` to the
     panel when they change.
   - Stats (updates, bytes, max ms) for a control port command `display`.
   - Later: the shadow-buffer span diff (section 2.5).
5. **Touch reader**, `port/host/linux/ft6206.h/.cpp`, `CFT6206Reader`: a
   thread.
   - Opens the bus: `/dev/i2c-N`, or `of:i2c@1d000`, resolved through
     `/sys/class/i2c-dev/*/device/of_node`. Uses `I2C_SLAVE`, or `I2C_RDWR`
     with a combined write and read.
   - Checks the chip ID (0xA8) and writes the threshold (0x80 = 40, as MDT
     does).
   - Waits for INT (falling edge), with a 20 ms poll while touched to catch
     moves and the release. Without INT, it polls at 60 Hz.
   - Maps raw to sketch coordinates with `rot=0|1` (MDT's `touch_rotation`
     formulas, section 4), then to canvas pixels, and calls
     `host_touch_set (bTouched, x, y)`.
   - A note on the alternative: an Arduino `Wire` (TwoWire) shim over
     i2c-dev would let MDT's own `Adafruit_FT6206` run unchanged. It doesn't
     fit the host's `circle_touch_read()` path today, so it is not planned.
6. **Front end**, `port/host/linux/main.cpp` (and `Usage()`):
   - `--display sdl|none|spi:DEV[,dc=LINE][,reset=LINE][,bl=LINE][,hz=N][,bpw=auto|8|16|64][,rotate=0|180][,byteorder=...]|sim`.
     `none` is today's `--headless`, which stays as an alias.
   - `--touch none|i2c:DEV[,addr=0x38][,int=LINE][,rot=0|1][,hz=N]|sim`.
   - The defaults also come from `$MDT_DISPLAY` and `$MDT_TOUCH`.
   - With `spi`, there is no SDL video (the headless loop, `Control.Poll()`).
     The audio choice is unchanged: `--audio` stays explicit, as in headless,
     or `spi` turns audio on by default (open question). The control port
     works as before, and screenshots come from the canvas.
   - Add the sources to `port/host/CMakeLists.txt` (Linux only; not the
     Android build).
7. **Packaging:**
   - `port/packaging/alpine/90-microdexed-touch.rules` (section 6);
   - a new `microdexed-touch.modprobe` installed to
     `/etc/modprobe.d/microdexed-touch.conf` by the `APKBUILD`;
   - `microdexed-touch.sh` passes `MDT_DISPLAY`/`MDT_TOUCH` from an
     environment file, if there is one;
   - bump `pkgrel`.
   - nura-builds (not this repo): the dts patch in the kernel package, as its
     own commit there.
8. **Tests** (the existing `.sim` tests keep their arguments, so they don't
   change):
   - `--display sim`: the panel driver's transport feeds a small ILI9341
     decoder (CASET, PASET, RAMWR, MADCTL) into a 320×240 "panel memory".
     A control port command `panel-check` compares it with the canvas and
     returns the mismatching pixel count. It also tests the 64-bit packing
     and the alignment, through an option that emulates the 64-bit word
     order.
   - `--touch sim`: a control port command `ft6206 X Y|up` sets the
     simulated registers, which the real reader code polls.
   - A new `port/tests/host/spidisplay.sim`: navigate several pages,
     `panel-check` after each; tap through `ft6206` and check the screen
     changed, as `navigation.sim` does with touch.
   - `run.sh` gets per-test extra arguments, or the new test starts its own
     instance.
   - A fake spidev at the kernel level (CUSE) isn't worth it: the transport
     interface covers the logic, and the hardware covers the rest.
9. **Hardware bring-up on the N2:**
   - a colour-bar test (`mdt --display-test`, or a control port command):
     checks the byte order and rotation;
   - then MDT itself;
   - measure fps, CPU and the clock at 40 and 50 MHz;
   - try `bpw=16` (PIO) for comparison;
   - write the numbers back into this plan.
10. **Pi:** the same binary with Pi line names and `bpw=8`. Check the
    `config.txt` settings and the frame rate.

## 11. Open questions for the user

1. **Which display module exactly** (the MDT kit's red 2.8"/3.2" ILI9341
   module, an Adafruit #2090 breakout, an MDT PCB)? This decides its pin
   labels, whether VCC has an LDO (5 V or 3.3 V), how the LED pin is driven,
   and whether CTP_RST is there.
2. ~~Is anything wired to the header?~~ Answered: nothing yet. Section 5 is
   the wiring to use.
3. **Pins:** is the PiTFT-compatible layout (D/C 22, INT 18, RST 16, BL 12,
   touch on 3/5) fine? Or touch on 27/28 (no i2c DT change, shared with the
   RTC, 100 kHz)?
4. **The spidev compatible:** `rohm,dh2228fv` (no glue), `driver_override`
   with `ilitek,ili9341` (honest DT, a udev bind rule), or our own compatible
   with a spidev patch?
5. **Device access:** the `audio` group (like the hidraw rule) or new
   `spi`/`i2c`/`gpio` groups? And the `spidev bufsiz` option in the MDT
   package or in nura-builds' device package (`kernel-cmdline.conf` or
   modprobe.d)?
6. **Look:** 1:1 320×240 with MDT's original fonts (the Teensy look, the
   plan's assumption), or something else?
7. **Backlight:** always on (tied high), or a GPIO for on/off (DISPOFF and the
   screen saver)? MDT's brightness is VMCTR2 as on the Teensy, which is not a
   backlight PWM.
8. **Clock target:** 50 MHz as on the Teensy (short wires), or 40 MHz by
   default?
9. **Audio default** with `--display spi`: on (like a window), or explicit
   (like headless)?
10. **The Pi target:** which OS (Zynthian OS, Raspberry Pi OS, postmarketOS),
    and is the Zynthian V4 board attached? Its ILI9486 uses the same SPI0 and
    GPIO 22/24/25.

## Sources

- Kernel (mainline):
  - [spi-meson-spicc.c](https://github.com/torvalds/linux/blob/master/drivers/spi/spi-meson-spicc.c)
  - [spidev.c](https://github.com/torvalds/linux/blob/master/drivers/spi/spidev.c)
  - [meson-g12b-odroid-n2.dtsi](https://github.com/torvalds/linux/blob/master/arch/arm64/boot/dts/amlogic/meson-g12b-odroid-n2.dtsi)
  - [meson-g12-common.dtsi](https://github.com/torvalds/linux/blob/master/arch/arm64/boot/dts/amlogic/meson-g12-common.dtsi)
  - [pinctrl-meson-g12a.c](https://github.com/torvalds/linux/blob/master/drivers/pinctrl/meson/pinctrl-meson-g12a.c)
  - [meson-g12a-gpio.h](https://github.com/torvalds/linux/blob/master/include/dt-bindings/gpio/meson-g12a-gpio.h)
  - [clk/meson/g12a.c](https://github.com/torvalds/linux/blob/master/drivers/clk/meson/g12a.c)
- SPICC DMA patch:
  - [v1](https://lkml.indiana.edu/hypermail/linux/kernel/2504.1/00157.html)
  - [v2](https://lkml.rescloud.iu.edu/2504.1/09228.html)
  - [review](https://lkml.indiana.edu/hypermail/linux/kernel/2505.0/00696.html)
  - [LWN](https://lwn.net/Articles/1016807/)
  - Commit 18197e98353d, first in v6.16.
- [CoreELEC: SPI performance on C4/N2](https://discourse.coreelec.org/t/hardware-gpio-improvements-spi-performance/13338)
- [CoreELEC: spidev on the N2](https://discourse.coreelec.org/t/spidev-coreelec-9-2-2/11178)
- [Radxa forum: SPI clock on G12A](https://forum.radxa.com/t/is-there-a-way-to-increase-spi-clock-speed/8897)
- [Armbian overlays](https://docs.armbian.com/User-Guide_Armbian_overlays)
- [Armbian: I2C on the N2+](https://forum.armbian.com/topic/24417-i2c-and-uart-issue-on-odroid-n2)
- [The upstream N2 spicc0 patch (Hyeonki Hong)](https://patchwork.kernel.org/comment/23429815/)
- [fbcp-ili9341](https://github.com/juj/fbcp-ili9341)
- Hardkernel wiki pages (not readable from here, HTTP 403):
  - [SPI](https://wiki.odroid.com/odroid-n2/application_note/gpio/spi)
  - [expansion connectors](https://wiki.odroid.com/odroid-n2/hardware/expansion_connectors)
- The nura-builds session (`run-zynthian-qt-cage`), 2026-11-28: the kernel,
  config, boot, live DT and permissions on the running N2.
