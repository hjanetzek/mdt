#!/bin/sh
#
# amyx-import.sh - imports amyx's DSP slot plugins (github.com/hjanetzek/amyx,
# the amyx_dsp API; formerly tulipcc's tulip/amyboard/dsp) with the Mutable
# Instruments sources they use into MicroDexed-touch's third-party/Synth_AMYX,
# as vendored copies (port/PLUGIN_PLAN_RINGS.md):
#
#   include/amyx_dsp.h      the plugin API (dsp/amyx_dsp.h)
#   amyx/                   the glue of the MI plugins (mi_glue.h, modal_res.cc, ...)
#   mi/                     the eurorack / stmlib sources as amyx's
#                           mi_prepare.py stages them (patched copies in place
#                           of the originals), only the files the plugins use
#   src/amyx_*.cpp          one translation unit per source (generated here:
#                           unique object names for the ports' builds)
#   LICENSE, NOTICE, VERSION  amyx's licence, the MI notice, the commits
#
#   tools/amyx-import.sh [--amyx DIR|URL] [--rev REV] [--src DIR] [--pristine] [PLUGIN ...]
#
#   --amyx     amyx: a local clone (default: the amyx submodule of
#              ~/bastel/github/amyx-bazzline, read only: its checkout stays)
#              or a URL (cloned into a scratch directory, e.g.
#              https://github.com/hjanetzek/amyx)
#   --rev      its revision (default origin/main, else main; committed files only)
#   --src      a fetch directory of amyx's dsp/mi/fetch.sh (eurorack, stmlib at
#              the pinned commits, checked; e.g. <amyx>/dsp/mi/src); default:
#              fetch.sh fetches them (network) into a temporary directory
#   --pristine without MDT's changes (marked "MDT:", applied below)
#   PLUGIN     mi.list names (default modal_res)
#
# --vintage: amyx-vintage's plugins (github.com/hjanetzek/amyx-vintage, the
# PicoVintageSynthCollection engines as amyx plugins; GPL-3) into
# third-party/Synth_AMYX_Vintage instead (port/PLUGIN_PLAN_VSC.md section 7),
# vendored as amyx-vintage has them (Bazz, by contrast, is compiled from an
# amyx-bazzline checkout: not distributable):
#
#   plugins/<id>/           the amyx adapter of each plugin (with its <id>.cmake)
#   third_party/<engine>/   the engines they use (LICENSE, README, sources)
#   tools/                  amyx-vintage's tools (mt_tapes.py: MT's tape files
#                           for the SD card's /VINTAGE, test tapes)
#   src/amyxv_<id>_*.c|cpp  one translation unit per source (generated here:
#                           unique object names; <id>.cmake's definitions as
#                           #defines in front)
#   LICENSE, NOTICE, VERSION  amyx-vintage's licence and notice, the commits
#
#   tools/amyx-import.sh --vintage [DIR] [--rev REV] [PLUGIN ...]
#
#   DIR        a local amyx-vintage checkout (default
#              ~/bastel/github/amyx-vintage-md; read only), or a URL
#   --rev      its revision (default HEAD; committed files only)
#   PLUGIN     plugins.list ids (default: all of them)
#
# The plugins compile against Synth_AMYX's include/amyx_dsp.h (MDT has one
# amyx_dsp.h); <id>.cmake's include directories are printed (they go into
# library.json and mdt-sources.mk's AMYXV_INCLUDE: MDT's files, kept).
#
# Shows the change against the committed copy (git diff --stat).
set -eu

PORT="$(cd "$(dirname "$0")/.." && pwd)"
MDT="$PORT/../MicroDexed-touch"
DEST="$MDT/third-party/Synth_AMYX"
AMYX="$HOME/bastel/github/amyx-bazzline/amyx"
REV=
SRC=
PRISTINE=
VINTAGE=
while [ $# -gt 0 ]; do
	case "$1" in
	--vintage)
		VINTAGE="$HOME/bastel/github/amyx-vintage-md"
		shift
		# the checkout: a directory with plugins/plugins.list, or a URL
		case "${1:-}" in
		*://*|git@*) VINTAGE="$1"; shift ;;
		*) if [ -n "${1:-}" ] && [ -f "$1/plugins/plugins.list" ]; then VINTAGE="$(cd "$1" && pwd)"; shift; fi ;;
		esac ;;
	--amyx) AMYX="$2"; shift 2 ;;
	--rev) REV="$2"; shift 2 ;;
	--src) SRC="$(cd "$2" && pwd)"; shift 2 ;;
	--pristine) PRISTINE=1; shift ;;
	-*) echo "usage: $0 [--amyx DIR|URL] [--rev REV] [--src DIR] [--pristine] [PLUGIN ...]" >&2
	    echo "       $0 --vintage [DIR|URL] [--rev REV] [PLUGIN ...]" >&2; exit 1 ;;
	*) break ;;
	esac
done

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# ---- amyx-vintage's plugins (--vintage) ----
if [ -n "$VINTAGE" ]; then
	DEST="$MDT/third-party/Synth_AMYX_Vintage"
	if [ ! -d "$VINTAGE" ]; then
		git clone -q --no-checkout "$VINTAGE" "$TMP/vintage.git"
		VINTAGE="$TMP/vintage.git"
	fi
	COMMIT="$(git -C "$VINTAGE" rev-parse "${REV:-HEAD}^{commit}")"
	V="$TMP/v"
	mkdir -p "$V"
	git -C "$VINTAGE" archive "$COMMIT" plugins third_party LICENSE NOTICE | tar -x -C "$V"
	if git -C "$VINTAGE" cat-file -e "$COMMIT:tools" 2>/dev/null; then
		git -C "$VINTAGE" archive "$COMMIT" tools | tar -x -C "$V"
	fi
	[ $# -gt 0 ] || set -- $(sed -e 's/#.*//' -e 's/[[:space:]].*//' "$V/plugins/plugins.list" | grep -v '^$')
	OUT="$TMP/out"
	mkdir -p "$OUT/plugins" "$OUT/third_party" "$OUT/src"
	cp "$V/LICENSE" "$V/NOTICE" "$OUT/"
	[ -d "$V/tools" ] && cp -a "$V/tools" "$OUT/"
	{
		echo "amyx-vintage $COMMIT ($(git -C "$VINTAGE" log -1 --format=%cs "$COMMIT"))"
		echo "amyx $(git -C "$VINTAGE" rev-parse "$COMMIT:amyx") (amyx-vintage's submodule; MDT compiles against Synth_AMYX's amyx_dsp.h)"
		echo "plugins $*"
	} > "$OUT/VERSION"
	for P in "$@"; do
		[ -d "$V/plugins/$P" ] || { echo "$P: not in amyx-vintage's plugins/" >&2; exit 1; }
		# <id>.cmake's lists, as amyx/dsp/extra_plugins.cmake reads them (host target)
		cat > "$TMP/read.cmake" <<-EOF
		set(AMYX_PLUGIN_NAME $P)
		set(AMYX_PLUGIN_DIR $V/plugins/$P)
		set(AMYX_TARGET host)
		set(AMYX_PLUGIN_SOURCES "")
		set(AMYX_PLUGIN_GLOB ON)
		set(AMYX_PLUGIN_INCLUDE_DIRS "")
		set(AMYX_PLUGIN_DEFINITIONS "")
		set(AMYX_PLUGIN_COMPILE_OPTIONS "")
		foreach(f $V/plugins/$P/$P.cmake $V/plugins/$P/plugin.cmake)
		  if(EXISTS \${f})
		    include(\${f})
		  endif()
		endforeach()
		foreach(v SOURCES GLOB INCLUDE_DIRS DEFINITIONS COMPILE_OPTIONS)
		  string(REPLACE ";" " " l "\${AMYX_PLUGIN_\${v}}")
		  message("\${v}=\${l}")
		endforeach()
		EOF
		cmake -P "$TMP/read.cmake" > "$TMP/lists-$P" 2>&1
		python3 - "$V" "$OUT" "$P" "$TMP/lists-$P" <<'EOF'
# the plugin dir, the third_party dirs its sources and include dirs are in,
# a translation unit per source
import glob, os, shutil, sys
v, out, p, lists = sys.argv[1:]
L = dict(l.rstrip('\n').split('=', 1) for l in open(lists) if '=' in l)
pdir = os.path.join(v, 'plugins', p)
rel = lambda x: os.path.normpath(os.path.join(pdir, x))
srcs = [rel(s) for s in L['SOURCES'].split()]
if L['GLOB'] in ('ON', 'TRUE', '1', 'YES'):
    srcs = sorted(sum((glob.glob(os.path.join(pdir, '*.' + e)) for e in ('c', 'cpp', 'cc')), [])) + srcs
incs = [pdir] + [rel(i) for i in L['INCLUDE_DIRS'].split()]
def top(path):          # plugins/<p> or third_party/<engine>
    r = os.path.relpath(path, v).split(os.sep)
    if r[0] == 'plugins' and len(r) > 1 and r[1] == p:
        return os.path.join(*r[:2])
    if r[0] == 'third_party' and len(r) > 1:
        return os.path.join(*r[:2])
    sys.exit('amyx-import: %s: %s is outside plugins/%s and third_party/' % (p, path, p))
for d in sorted({top(x) for x in srcs + incs}):
    if not os.path.exists(os.path.join(out, d)):
        shutil.copytree(os.path.join(v, d), os.path.join(out, d))
defs = []
for d in L['DEFINITIONS'].split():
    n, _, val = d.partition('=')
    defs.append('#define %s %s\n' % (n, val or '1'))
for s in srcs:
    stem, ext = os.path.splitext(os.path.basename(s))
    name = 'amyxv_%s_%s%s' % (p, stem, '.cpp' if ext == '.cc' else ext)
    path = os.path.join(out, 'src', name)
    if os.path.exists(path):
        sys.exit('amyx-import: %s twice' % name)
    with open(path, 'w') as f:
        f.write('// MDT: generated by port/tools/amyx-import.sh --vintage: %s as its own translation unit\n'
                '// (a unique object name in the ports\' builds; the include dirs: library.json, mdt-sources.mk)\n'
                % os.path.relpath(s, v))
        f.write(''.join(defs))
        f.write('#include "../%s"\n' % os.path.relpath(s, v))
print('%s: %d sources; include dirs: %s; compile options (not taken): %s' % (
    p, len(srcs), ' '.join('-I ' + os.path.relpath(i, v) for i in incs), L['COMPILE_OPTIONS'] or '-'))
EOF
	done
	# MDT's own files stay: README.md, library.json, include/
	for f in README.md library.json include; do
		[ -e "$DEST/$f" ] && cp -a "$DEST/$f" "$OUT/"
	done
	rm -rf "$DEST"
	mkdir -p "$DEST"
	cp -a "$OUT/." "$DEST/"
	echo "Synth_AMYX_Vintage: $(head -1 "$DEST/VERSION")"
	git -C "$MDT" add -N third-party/Synth_AMYX_Vintage 2>/dev/null || true
	git -C "$MDT" diff --stat -- third-party/Synth_AMYX_Vintage | tail -5
	exit 0
fi

# ---- amyx's MI plugins ----
[ $# -gt 0 ] || set -- modal_res

# amyx: a URL is cloned (no checkout), a local clone only read
if [ ! -d "$AMYX" ]; then
	git clone -q --no-checkout "$AMYX" "$TMP/amyx.git"
	AMYX="$TMP/amyx.git"
fi
if [ -z "$REV" ]; then
	REV=main
	git -C "$AMYX" rev-parse -q --verify origin/main^{commit} > /dev/null && REV=origin/main
fi
# amyx's DSP directory at REV (committed files only)
COMMIT="$(git -C "$AMYX" rev-parse "$REV^{commit}")"
git -C "$AMYX" archive "$COMMIT" dsp LICENSE | tar -x -C "$TMP"
DSP="$TMP/dsp"

# the MI sources at fetch.sh's pinned commits
pinned()	# dir: the commit fetch.sh pins
{
	sed -n "s|^fetch $1 [^ ]* \([0-9a-f]*\)$|\1|p" "$DSP/mi/fetch.sh"
}
if [ -n "$SRC" ]; then
	for d in eurorack stmlib; do
		have="$(git -C "$SRC/$d" rev-parse HEAD)"
		[ "$have" = "$(pinned $d)" ] || { echo "$SRC/$d: $have, fetch.sh pins $(pinned $d)" >&2; exit 1; }
		[ -z "$(git -C "$SRC/$d" status --porcelain --untracked-files=no)" ] || { echo "$SRC/$d: modified" >&2; exit 1; }
	done
else
	SRC="$TMP/src"
	sh "$DSP/mi/fetch.sh" "$SRC"
fi

OUT="$TMP/out"
mkdir -p "$OUT/include" "$OUT/amyx" "$OUT/mi" "$OUT/src"
cp "$DSP/amyx_dsp.h" "$OUT/include/"
cp "$TMP/LICENSE" "$OUT/LICENSE"
cp "$DSP/mi/NOTICE" "$OUT/NOTICE"
cp "$SRC/stmlib/LICENSE" "$OUT/mi/LICENSE-stmlib"

{
	echo "amyx $COMMIT ($REV, $(git -C "$AMYX" log -1 --format=%cs "$COMMIT"))"
	echo "eurorack $(pinned eurorack)"
	echo "stmlib $(pinned stmlib)"
} > "$OUT/VERSION"

for PLUGIN in "$@"; do
	line="$(sed 's/#.*//' "$DSP/mi/mi.list" | awk -v p="$PLUGIN" '$1 == p')"
	[ -n "$line" ] || { echo "$PLUGIN: not in mi.list" >&2; exit 1; }
	FAMILY="$(echo "$line" | awk '{print $2}')"
	GLUE="$(echo "$line" | awk '{print $3}')"
	STAGE="$TMP/stage-$PLUGIN"
	python3 "$DSP/mi/tools/mi_prepare.py" --src "$SRC" --family "$FAMILY" --out "$STAGE" > "$TMP/list-$PLUGIN"
	python3 - "$TMP/list-$PLUGIN" "$STAGE/inc" "$SRC" "$DSP" "$OUT" "$PLUGIN" "$GLUE" "${CXX:-c++}" <<'EOF'
# the sources of the list, the glue and every header they include, into OUT
# (staged copies in place of the originals); a translation unit per source
import os, shutil, subprocess, sys
lst, inc, src, dsp, out, plugin, glue, cxx = sys.argv[1:]
er = os.path.join(src, 'eurorack')
def dest(path):			# the vendored path of a source or header, None: not ours
    p = os.path.realpath(path)
    for base, to in ((os.path.realpath(inc), 'mi'), (os.path.realpath(er), 'mi'),
                     (os.path.realpath(src), 'mi'), (os.path.realpath(os.path.join(dsp, 'mi')), 'amyx'),
                     (os.path.realpath(os.path.join(dsp, 'mpe')), 'amyx')):   # amyx_mpe_route.h (API 9)
        if p.startswith(base + os.sep):
            rel = os.path.relpath(p, base)
            if to == 'mi' and base != os.path.realpath(inc) and os.path.exists(os.path.join(inc, rel)):
                return None	# the staged copy replaces it
            return os.path.join(to, rel)
    if p == os.path.realpath(os.path.join(dsp, 'amyx_dsp.h')):
        return 'include/amyx_dsp.h'
    return None
sources = []
includes = []
for l in open(lst):
    kind, path = l.split()
    if kind in ('instance', 'shared'):
        sources.append(path)
    elif kind == 'include':  # (mi_prepare.py since amyx-mi: the fork's amyx/ first, shadowing stmlib's files)
        includes.append(path)
if includes:
    inc = includes[0]  # the fork's amyx/: its files replace the originals (vendored at their paths)
sources.append(os.path.join(dsp, 'mi', glue))
flags = ['-std=gnu++17', '-DTEST', '-MM', '-I', inc, '-I', src, '-I', er, '-I', os.path.join(dsp, 'mi'), '-I', dsp,
         '-I', os.path.join(dsp, 'mpe')]
files = set()
for s in sources:
    deps = subprocess.run([cxx] + flags + [s], check=True, capture_output=True, text=True).stdout
    deps = deps.replace('\\\n', ' ').split(':', 1)[1].split()
    for d in deps:
        v = dest(d)
        if v is None and not os.path.realpath(d).startswith(os.path.realpath(src) + os.sep):
            sys.exit('amyx-import: %s: %s is outside the sources' % (s, d))  # (None in src: shadowed by a staged copy)
        if v:
            files.add((d, v))
for d, v in sorted(files, key=lambda x: x[1]):
    os.makedirs(os.path.dirname(os.path.join(out, v)), exist_ok=True)
    shutil.copyfile(d, os.path.join(out, v))
# one translation unit per source: amyx_<family>_<stem>.cpp, the glue amyx_<plugin>.cpp
for s in sources:
    v = dest(s)
    rel = os.path.relpath(v, 'mi') if v.startswith('mi/') else os.path.relpath(v, 'amyx')
    if v.startswith('amyx/'):
        name = 'amyx_%s.cpp' % plugin
        body = ('// the glue\'s name (mi_glue.h): unprefixed, one symbol per plugin\n'
                '#define amyx_mi_name amyx_mi_name_%s\n'
                '#include "amyx_build.h"\n'
                '#include "%s"\n'
                'extern "C" const char amyx_mi_name_%s[] = "%s";\n') % (plugin, rel, plugin, plugin)
    else:
        parts = rel.split('/')
        name = 'amyx_%s_%s.cpp' % (parts[0], os.path.splitext(parts[-1])[0])
        body = '#include "amyx_build.h"\n#include "%s"\n' % rel
    path = os.path.join(out, 'src', name)
    if os.path.exists(path):
        sys.exit('amyx-import: %s twice' % name)
    with open(path, 'w') as f:
        f.write('// MDT: generated by port/tools/amyx-import.sh: %s as its own translation unit\n'
                '// (a unique object name in the ports\' builds; the flags: library.json, mdt-sources.mk)\n' % rel)
        f.write(body)
EOF
done

# MDT's changes to the vendored copy (marked "MDT:"), each anchored
if [ -z "$PRISTINE" ]; then
	python3 - "$OUT" <<'EOF'
import os, sys
out = sys.argv[1]
def patch(rel, old, new, upstream=None):
    p = os.path.join(out, rel)
    if not os.path.exists(p):
        return
    t = open(p).read()
    if upstream and upstream in t:
        return  # upstream has the change itself
    if t.count(old) != 1:
        sys.exit('amyx-import: %s changed upstream (%r); update the MDT patch' % (rel, old[:40]))
    open(p, 'w').write(t.replace(old, new))
# the process-wide rate is written only when it changes: a second instance's
# init() (MDT's UI thread) then never writes what another slot's render reads
patch('amyx/modal_res.cc', '    rings::kSampleRate = sr;   // before anything derives from it (strummer, Part, filters)\n',
      '    if (rings::kSampleRate != sr)   // MDT: written only when it changes (another instance renders)\n'
      '        rings::kSampleRate = sr;   // before anything derives from it (strummer, Part, filters)\n',
      'if (rings::kSampleRate != sr) rings::kSampleRate = sr;')  # (amyx has it since 3ebfcfeb's line)
EOF
fi

# MDT's own files stay: README.md, library.json, src/amyx_build.h
for f in README.md library.json src/amyx_build.h; do
	[ -f "$DEST/$f" ] && { mkdir -p "$(dirname "$OUT/$f")"; cp "$DEST/$f" "$OUT/$f"; }
done
rm -rf "$DEST"
mkdir -p "$DEST"
cp -a "$OUT/." "$DEST/"

echo "Synth_AMYX: $(cat "$DEST/VERSION" | tr '\n' ' ')"
git -C "$MDT" add -N third-party/Synth_AMYX 2>/dev/null || true
git -C "$MDT" diff --stat -- third-party/Synth_AMYX | tail -5
