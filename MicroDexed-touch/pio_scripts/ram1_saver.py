# ram1_saver.py - frees RAM1 on the Teensy 4.1 (PlatformIO pre: script)
#
# Works on the compiled objects, the sources stay as they are:
#   - COLD_CODE: the code of these files goes to the flash (as with FLASHMEM).
#     They are UI, SD card and USB joystick code, nothing that runs per audio
#     block. RAM1 gives code whole 32 KB banks, so it takes them all to free one.
#   - all start-up code (".text.startup": the constructors of global objects, run
#     once before setup()) of these and of MicroDexed-touch's own files
#   - COLD_FUNCTIONS: single functions of files that otherwise stay
#   - the plain string literals of MicroDexed-touch's own files go to the flash
#     (as with F() / PSTR()).
#
# Off for one environment:  custom_ram1_saver = no   (platformio.ini)

Import("env")

import os
import subprocess

COLD_CODE = ("UI.cpp", "dexed_sd.cpp",
             # pages, files and tools; the display drivers stay in RAM1 (fast redraws)
             "unified_seq_ui.cpp", "unified_seq_ui_patt.cpp", "unified_seq_ui_song.cpp", "unified_seq_ui_live.cpp",
             "unified_seq_ui_track.cpp", "unified_seq_ui_views.cpp", "unified_seq_io.cpp", "unified_seq_tools.cpp",
             "virtualkeyboard.cpp", "filemanager.cpp", "system_tests.cpp")
# the same for files of the Teensy libraries: (part of the path, file names)
COLD_LIBS = (
    # USB host: only what runs when something is plugged in, hubs and gamepads
    # (ehci.cpp with the interrupt and midi.cpp stay in RAM1)
    ("usbhost_t36", ("joystick.cpp", "enumeration.cpp", "hub.cpp", "hid.cpp", "print.cpp")),
    # the SD cards: files and folders (no audio object reads a card)
    ("fatlib", ("FatFile.cpp", "FatFileLFN.cpp", "FatFileSFN.cpp", "FatName.cpp", "FatPartition.cpp", "FatVolume.cpp",
                "FatFilePrint.cpp", "FatDbg.cpp")),
    ("fslib", ("FsFile.cpp", "FsNew.cpp", "FsVolume.cpp")),
    ("sdfat", ("FsUtf.cpp", "FsName.cpp", "FsDateTime.cpp", "FsCache.cpp", "upcase.cpp",
               "SdSpiCard.cpp", "SdCardInfo.cpp")),   # SdioTeensy.cpp (with the interrupt) stays
    (os.sep + "sd" + os.sep, ("SD.cpp",)),
    # SdFat's exFAT (cards from 64 GB on: read through the flash cache) and formatters
    ("exfatlib", ("ExFatFile.cpp", "ExFatFilePrint.cpp", "ExFatFileWrite.cpp", "ExFatFormatter.cpp",
                  "ExFatName.cpp", "ExFatPartition.cpp", "ExFatVolume.cpp")),
    ("fatlib", ("FatFormatter.cpp",)),
)
# (mangled names) emptying the reverbs' buffers, when a type is chosen
COLD_FUNCTIONS = ("_ZN15Galactic2Reverb5resetEv", "_ZN15Galactic3Reverb5resetEv", "_ZN14GalacticReverb5beginEv",
                  "_ZN14GalacticReverb5clearEv")
SCRIPT = env.File("$PROJECT_DIR/pio_scripts/ram1_saver.py")
SRC_DIR = os.path.normcase(os.path.realpath(env.subst("$PROJECT_SRC_DIR")))


def cold_lib(path):
    p = path.lower()
    return any(part in p and os.path.basename(p) in [n.lower() for n in names] for part, names in COLD_LIBS)


COLD_LIB_FILES = set(n for _, names in COLD_LIBS for n in names)


def move_sections(target, source, env):
    # source: the compiled object; target: the copy that gets linked
    obj, out = source[0].get_abspath(), target[0].get_abspath()
    name = os.path.basename(obj)[:-2]                      # UI.cpp.o -> UI.cpp
    objcopy = env.subst("$OBJCOPY")
    objdump = objcopy.replace("objcopy", "objdump")
    # full paths: Windows does not search the PATH of env["ENV"]
    objcopy = env.WhereIs(objcopy) or objcopy
    objdump = env.WhereIs(objdump) or objdump
    run = dict(capture_output=True, text=True, env=env["ENV"])

    listing = subprocess.run([objdump, "-h", "-w", obj], **run)
    if listing.returncode:
        print("ram1_saver: objdump %s: %s" % (name, listing.stderr.strip()))
        return 1
    args = []
    for line in listing.stdout.splitlines():
        p = line.split()
        if len(p) < 7 or not p[0].isdigit():
            continue
        sec = p[1]
        new = None
        if (name in COLD_CODE or name in COLD_LIB_FILES) and (sec == ".text" or sec.startswith(".text.")):
            new = ".flashmem" + sec[5:]
        elif sec.startswith(".text.startup") or (sec.startswith(".text.") and sec[6:] in COLD_FUNCTIONS):
            new = ".flashmem" + sec[5:]
        elif sec.startswith(".rodata") and ".str1." in sec:
            new = ".progmem" + sec[7:]
        if new:
            args.append('--rename-section "%s=%s"' % (sec, new))
    # a response file: Windows limits the length of a command line
    resp = out + ".args"
    with open(resp, "w") as f:
        f.write("\n".join(args))
    r = subprocess.run([objcopy, "@" + resp, obj, out], **run)
    os.remove(resp)
    if r.returncode:
        print("ram1_saver: objcopy %s: %s" % (name, r.stderr.strip()))
        return 1
    return 0


# compiled for speed (-O2) and not for size: the code that runs for every sample.
# They fit into the rest of the last 32 KB bank, RAM1 stays as it is.
FAST_CODE = ("fm_op_kernel.cpp", "enginemki.cpp", "effect_platervbstereo.cpp")


def middleware(env, node):
    path = os.path.normcase(os.path.realpath(node.srcnode().get_abspath()))
    own = path.startswith(SRC_DIR + os.sep)
    if os.path.basename(path).lower() in FAST_CODE:
        env = env.Clone()
        env.Append(CCFLAGS=["-O2"])
        if not own:
            return env.Object(node)
    if not path.endswith((".cpp", ".c")):
        return node
    if not own and not cold_lib(path):
        return node
    obj = env.Object(node)
    moved = env.Command(obj[0].get_path()[:-2] + ".ram1.o", obj[0],
                        env.VerboseAction(move_sections, "Moving out of RAM1 $TARGET"))
    env.Depends(moved, SCRIPT)
    return moved[0]


# ---- the linker's part: libraries, the C library and the core -----------------
# A copy of the core's linker script with these lines first: what they match goes to
# the flash instead of RAM1. All of it is setup, text formatting, file, USB plugging
# and menu code, nothing that runs per audio block, and no interrupt of the audio.
COLD_LINK_CODE = [
    "*(.text.startup .text.startup.*)",                       # constructors of global objects
    "*(.text._ZN*C1Ev .text._ZN*C2Ev .text._ZN5DexedC1Eht .text._ZN5DexedC2Eht)",
] + ["*libc_a-%s.o(.text .text.*)" % n for n in (             # printf(), strtol(), stdio, malloc()
    "dtoa", "mprec", "nano-vfprintf_i", "nano-vfprintf_float", "nano-svfprintf", "nano-vfprintf", "fflush", "findfp",
    "strtol", "strtoul", "strtod", "makebuf", "__atexit", "wsetup", "ecvtbuf", "efgcvt", "stdio", "utoa", "itoa", "wbuf",
    "vsnprintf", "snprintf", "vasnprintf", "vdprintf", "sprintf", "fprintf", "mallinfor", "mallocr", "freer", "reallocr",
    "callocr", "strtok", "strtok_r", "init", "assert", "fwalk", "strlcat", "strlcpy", "strstr", "strcasecmp", "strrchr",
    "strncat")
] + ["*libm_a-%s.o(.text .text.*)" % n for n in (             # maths: huge angles, error cases, tan() of doubles
    "k_rem_pio2", "kf_rem_pio2", "math_err", "math_errf", "k_tan", "s_tan")
] + ["*%s(.text .text.*)" % n for n in (
    "snprintf_lite.o", "functexcept.o", "nonstd.c.o", "Print.cpp.o", "WString.cpp.o", "DateTimeStrings.cpp.o", "Time.cpp.o",
    "usb_serial.c.o", "WireIMXRT.cpp.o", "sm_malloc_pool.c.o", "sm_free_pool.c.o", "sm_realloc_pool.c.o", "sm_pool.c.o",
    "LCDMenuLib2.cpp.o", "LCDMenuLib2_menu.cpp.o", "GPTChannel.cpp.o", "PIT.cpp.o", "error_handler.cpp.o")
] + ["*%s(%s)" % (n, " ".join(".text." + f for f in fs)) for n, fs in (
    ("HardwareSerial.cpp.o", ("_ZN19HardwareSerialIMXRT5begin*",)),
    ("SPI.cpp.o", ("_ZN8SPIClass5begin*", "_ZN8SPIClass7set*", "_ZN8SPIClass6set*")),
    ("interrupt.c.o", ("attachInterrupt",)),
    ("pwm.c.o", ("flexpwm_init", "quadtimer_init")),
    ("usb_serial.c.o", ("usb_serial_configure",)),
    ("usb_midi.c.o", ("usb_midi_configure",)),
    ("usb_audio.cpp.o", ("usb_audio_configure",)),
    # TeensyTimerTool: all but the interrupts
    ("config.cpp.o", ("_ZN15TeensyTimerTool5TMR_tILj?EE8getTimer*", "_ZN15TeensyTimerTool*8getTimer*", "*5begin*")),
    # USB host: plugging in and out; its interrupt and the transfers stay
    ("ehci.cpp.o", ("*allocate_interrupt_pipe*", "*delete_Pipe*", "_ZN7USBHost5beginEv", "*new_Pipe*", "*init_qTD*")),
    ("midi.cpp.o", ("_ZN14MIDIDeviceBase5claim*", "_ZN14MIDIDeviceBase10disconnect*", "_ZN14MIDIDeviceBase4init*")),
    # SD card: the start of a card; reading and writing stay
    ("SdioTeensy.cpp.o", ("_ZN8SdioCard5begin*", "_ZL8initSDHCv", "_ZL8cardCMD6*", "_ZN8SdioCard5erase*", "_ZL9setSdclk*")),
)]
COLD_LINK_DATA = ["*libm_a-%s.o(.rodata .rodata.*)" % n for n in (    # tables of pow(), exp() of doubles, huge angles
    "pow_log_data", "exp_data", "k_rem_pio2", "kf_rem_pio2", "e_rem_pio2", "ef_rem_pio2")
] + ["*libc_a-%s.o(.rodata .rodata.*)" % n for n in ("mprec", "ctype_", "nano-vfprintf_i", "nano-vfprintf_float")]


def cold_linker_script():
    core = env.PioPlatform().get_package_dir("framework-arduinoteensy")
    path = os.path.join(core or "", "cores", "teensy4", "imxrt1062_t41.ld")
    try:
        with open(path) as f:
            text = f.read()
    except OSError:
        text = ""
    code, data = "*(.flashmem*)", "*(.progmem*)"
    if text.count(code) != 1 or text.count(data) != 1:
        print("ram1_saver: unknown linker script, the libraries' code stays in RAM1")
        return
    nl = "\n\t\t"
    text = text.replace(code, code + nl + nl.join(COLD_LINK_CODE)).replace(data, data + nl + nl.join(COLD_LINK_DATA))
    out = os.path.join(env.subst("$BUILD_DIR"), "ram1_saver.ld")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    old = None
    if os.path.isfile(out):
        with open(out) as f:
            old = f.read()
    if old != text:
        with open(out, "w") as f:
            f.write(text)
    out = out.replace("\\", "/")
    env.BoardConfig().update("build.ldscript", out)
    env.Replace(LDSCRIPT_PATH=out)
    env.Depends("$BUILD_DIR/${PROGNAME}.elf", SCRIPT)


if str(env.GetProjectOption("custom_ram1_saver", "yes")).strip().lower() in ("no", "false", "0", "off"):
    print("ram1_saver: off")
else:
    env.AddBuildMiddleware(middleware)
    cold_linker_script()
