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
# Shows the change against the committed copy (git diff --stat).
set -eu

PORT="$(cd "$(dirname "$0")/.." && pwd)"
MDT="$PORT/../MicroDexed-touch"
DEST="$MDT/third-party/Synth_AMYX"
AMYX="$HOME/bastel/github/amyx-bazzline/amyx"
REV=
SRC=
PRISTINE=
while [ $# -gt 0 ]; do
	case "$1" in
	--amyx) AMYX="$2"; shift 2 ;;
	--rev) REV="$2"; shift 2 ;;
	--src) SRC="$(cd "$2" && pwd)"; shift 2 ;;
	--pristine) PRISTINE=1; shift ;;
	-*) echo "usage: $0 [--amyx DIR|URL] [--rev REV] [--src DIR] [--pristine] [PLUGIN ...]" >&2; exit 1 ;;
	*) break ;;
	esac
done
[ $# -gt 0 ] || set -- modal_res

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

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
                     (os.path.realpath(src), 'mi'), (os.path.realpath(os.path.join(dsp, 'mi')), 'amyx')):
        if p.startswith(base + os.sep):
            rel = os.path.relpath(p, base)
            if to == 'mi' and base != os.path.realpath(inc) and os.path.exists(os.path.join(inc, rel)):
                return None	# the staged copy replaces it
            return os.path.join(to, rel)
    if p == os.path.realpath(os.path.join(dsp, 'amyx_dsp.h')):
        return 'include/amyx_dsp.h'
    return None
sources = []
for l in open(lst):
    kind, path = l.split()
    if kind in ('instance', 'shared'):
        sources.append(path)
sources.append(os.path.join(dsp, 'mi', glue))
flags = ['-std=gnu++17', '-DTEST', '-MM', '-I', inc, '-I', src, '-I', er, '-I', os.path.join(dsp, 'mi'), '-I', dsp]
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
def patch(rel, old, new):
    p = os.path.join(out, rel)
    if not os.path.exists(p):
        return
    t = open(p).read()
    if t.count(old) != 1:
        sys.exit('amyx-import: %s changed upstream (%r); update the MDT patch' % (rel, old[:40]))
    open(p, 'w').write(t.replace(old, new))
# the process-wide rate is written only when it changes: a second instance's
# init() (MDT's UI thread) then never writes what another slot's render reads
patch('amyx/modal_res.cc', '    rings::kSampleRate = sr;   // before anything derives from it (strummer, Part, filters)\n',
      '    if (rings::kSampleRate != sr)   // MDT: written only when it changes (another instance renders)\n'
      '        rings::kSampleRate = sr;   // before anything derives from it (strummer, Part, filters)\n')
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
