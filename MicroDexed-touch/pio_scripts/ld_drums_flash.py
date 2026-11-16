# Synth Drums: run its code from flash instead of RAM1 (ITCM).
#
# RAM1 is split between code and variables in 32 KB blocks; the Synth Drums code (about 25 KB) pushes the code
# over a block boundary and costs 32 KB of RAM1 (the "free for local variables" of teensy_size). The render
# functions run fine from flash (the instruction cache keeps them), so with this script the linker places all code
# of the Synth Drums files in the flash section (.text.code, next to .flashmem) instead of .text.itcm.
#
# Opt-in, to be used together with -D SYNTH_DRUMS:
#   MDT_DRUMS_FLASH=1 PLATFORMIO_BUILD_FLAGS="-D SYNTH_DRUMS" pio run -e psram-capacitive
import os
Import("env")

if os.environ.get("MDT_DRUMS_FLASH") == "1":
    name = env.subst("$LDSCRIPT_PATH")      # the framework's script, found by its name through the linker's search path
    src = os.path.join(env.PioPlatform().get_package_dir("framework-arduinoteensy"), "cores", "teensy4", name)
    with open(src) as f:
        txt = f.read()
    marker = "\t\t*(.flashmem*)\n"
    assert marker in txt, "ld_drums_flash: marker not found in " + src
    objects = ("loom_drumline.c.o", "d909.c.o", "digisophie.c.o", "synth_drums.cpp.o", "synth_drums_glue.cpp.o")
    add = marker + "".join("\t\t*%s(.text*)\n" % o for o in objects)
    out = os.path.join(env.subst("$BUILD_DIR"), "drums_flash.ld")
    with open(out, "w") as f:
        f.write(txt.replace(marker, add, 1))
    env.Replace(LDSCRIPT_PATH=out)
    env.Replace(LINKFLAGS=[out if str(x) == name else x for x in env["LINKFLAGS"]])
    print("ld_drums_flash: Synth Drums code in flash, linker script", out)
