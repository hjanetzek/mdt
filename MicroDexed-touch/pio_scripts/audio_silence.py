# audio_silence.py - silence skipping for the Teensy builds (PlatformIO pre: script)
#
# MicroDexed-touch builds its whole audio graph at start, so every synth, mixer and
# effect is computed on every block, also when nothing plays. The ports skip silence
# in their copy of the Teensy Audio engine (port/addon/teensyaudio/AudioStream.cpp);
# this script gives the Teensy builds the same engine:
#
#   - it takes the installed core's AudioStream.cpp (cores/teensy4), inserts the
#     parts of audio_silence_core.cpp next to this script and writes the result to
#     the build folder: the installed Teensyduino is not changed,
#   - it builds that file in place of the core's (a build middleware),
#   - and defines AUDIO_SILENCE_SKIP for the whole build.
#
# If the core's file does not look as expected (another Teensyduino version), it
# says so and builds without silence skipping, exactly as before.
# Off for one environment:  custom_audio_silence_skip = no   (platformio.ini)

Import("env")

import os
import re

PARTS_FILE = env.subst("$PROJECT_DIR/pio_scripts/audio_silence_core.cpp")


def note(text):
    print("audio_silence: " + text)


def function_span(text, header_regex):
    """start of the header, position of its '{' and of the matching '}'"""
    m = re.search(header_regex, text)
    if not m:
        return None
    open_pos = text.index("{", m.end() - 1)
    depth = 0
    for i in range(open_pos, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return m.start(), open_pos, i
    return None


def make_core(core_text, parts):
    tx = function_span(core_text, r"void\s+AudioStream::transmit\s*\(\s*audio_block_t\s*\*\s*block\s*,\s*unsigned\s+char\s+index\s*\)\s*\{")
    if not tx:
        return None, "AudioStream::transmit() not found"
    start, open_pos, close_pos = tx
    text = (core_text[:start] + parts["PREFIX"] + "\n" + core_text[start:open_pos + 1] + "\n"
            + parts["TRANSMIT"] + "\n" + core_text[close_pos:])

    isr = function_span(text, r"void\s+software_isr\s*\(\s*void\s*\)[^\n;{]*\n?\s*\{")
    if not isr:
        return None, "software_isr() not found"
    start, open_pos, close_pos = isr
    text = text[:open_pos + 1] + "\n" + parts["ISR"] + "\n" + text[close_pos:]
    return text + "\n" + parts["SUFFIX"], None


def setup():
    option = env.GetProjectOption("custom_audio_silence_skip", "yes")
    if str(option).strip().lower() in ("no", "false", "0", "off"):
        note("off (custom_audio_silence_skip = %s)" % option)
        return

    core = env.BoardConfig().get("build.core", "")
    if core != "teensy4":
        note("not for this board (core %s): off" % core)
        return

    framework_dir = env.PioPlatform().get_package_dir("framework-arduinoteensy")
    core_file = os.path.join(framework_dir, "cores", core, "AudioStream.cpp")
    core_header = os.path.join(framework_dir, "cores", core, "AudioStream.h")
    try:
        with open(core_file, encoding="utf-8", errors="replace") as f:
            core_text = f.read().replace("\r\n", "\n")
        with open(core_header, encoding="utf-8", errors="replace") as f:
            header_text = f.read()
        with open(PARTS_FILE, encoding="utf-8") as f:
            parts_text = f.read().replace("\r\n", "\n")
    except OSError as e:
        note("WARNING: %s: built without silence skipping" % e)
        return

    # what the inserted code relies on in the core's header
    for needed in ("friend void software_isr(void);", "AudioConnection *destination_list;",
                   "audio_block_t **inputQueue;", "AudioStream *next_update;"):
        if needed not in header_text:
            note("WARNING: the core's AudioStream.h has no '%s' (another Teensyduino?): "
                 "built without silence skipping" % needed)
            return

    parts = {}
    for m in re.finditer(r"^//@@(\w+)\n(.*?)(?=^//@@\w+\n|\Z)", parts_text, re.S | re.M):
        parts[m.group(1)] = m.group(2)
    if set(parts) != {"PREFIX", "TRANSMIT", "ISR", "SUFFIX"}:
        note("WARNING: %s is damaged: built without silence skipping" % PARTS_FILE)
        return

    text, error = make_core(core_text, parts)
    if error:
        note("WARNING: %s in %s (another Teensyduino?): built without silence skipping" % (error, core_file))
        return

    out_dir = os.path.join(env.subst("$BUILD_DIR"), "mdt_audio_silence")
    os.makedirs(out_dir, exist_ok=True)
    out_file = os.path.join(out_dir, "AudioStream.cpp")
    old = None
    if os.path.exists(out_file):
        with open(out_file, encoding="utf-8") as f:
            old = f.read()
    if old != text:                         # unchanged: no rebuild
        with open(out_file, "w", encoding="utf-8") as f:
            f.write(text)

    core_path = os.path.normcase(os.path.realpath(core_file))

    def replace_core_file(env, node):
        if os.path.normcase(os.path.realpath(node.srcnode().get_abspath())) == core_path:
            return env.File(out_file)
        return node

    env.AddBuildMiddleware(replace_core_file, "*AudioStream.cpp")
    env.Append(CPPDEFINES=["AUDIO_SILENCE_SKIP"])
    note("on (the core's AudioStream.cpp built from %s)" % out_file)


setup()
