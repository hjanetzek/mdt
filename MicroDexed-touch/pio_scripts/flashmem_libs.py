# flashmem_libs.py - the code and const data of some vendored libraries go to
# flash on the Teensy 4.1, without FLASHMEM / PROGMEM in their sources.
#
# The Teensy's linker script puts every .text* section into ITCM (RAM1) and
# every .rodata* section into DTCM (RAM1 too); only .flashmem* and .progmem*
# stay in flash. The synth plugins' engines (port/PLUGIN_PLAN.md: plugin code
# in flash, through the instruction cache) are third-party code: after each
# of their objects is compiled, its .text.* sections are renamed .flashmem.*
# and its .rodata.* sections .progmem.* (objcopy; -ffunction-sections and
# -fdata-sections give each function and table its own section).
#
# As a PlatformIO pre-script it appends that step to the compile commands of
# the libraries in LIBS (their environments, through a build middleware); the
# step runs this file: flashmem_libs.py OBJCOPY OBJECT.
import os
import re
import subprocess
import sys

LIBS = ("Synth_AMYX", "Synth_AMYX_Vintage", "Synth_J6", "Synth_OB")  # third-party/<name>


def rename(objcopy, obj):
    readelf = re.sub(r"objcopy$", "readelf", objcopy)
    out = subprocess.run([readelf, "-SW", obj], capture_output=True, text=True, check=True).stdout
    args = []
    for name in sorted(set(re.findall(r"\]\s+(\.(?:text|rodata)(?:\.\S*)?)\s", out))):
        if name.startswith(".text"):
            new = ".flashmem" + name[len(".text"):]
        else:
            new = ".progmem" + name[len(".rodata"):]
        args += ["--rename-section", "%s=%s" % (name, new)]
    if args:
        subprocess.run([objcopy] + args + [obj], check=True)


if __name__ == "__main__":
    rename(sys.argv[1], sys.argv[2])
else:
    Import("env")  # noqa: F821 (SCons)
    script = os.path.abspath(os.path.join("pio_scripts", "flashmem_libs.py"))
    patched = set()

    def middleware(env, node):
        path = node.srcnode().get_abspath()
        if id(env) not in patched and any(os.sep + "third-party" + os.sep + lib + os.sep in path for lib in LIBS):
            patched.add(id(env))  # the library's own environment
            step = ' && "$PYTHONEXE" "%s" "$OBJCOPY" "$TARGET"' % script
            env.Replace(CCCOM=env["CCCOM"] + step, CXXCOM=env["CXXCOM"] + step)
        return node

    env.AddBuildMiddleware(middleware)  # noqa: F821
