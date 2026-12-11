#!/bin/bash
# Bring upstream MicroDexed-touch's new commits into this repository: filtered
# as its history here (no release/, .gitattributes, PDFs, zips; of blobs over
# 1 MB only the target's versions and hand-written source), under
# MicroDexed-touch/, on top of the last pull, as the branch "upstream".
#
#   port/tools/mdt-upstream-pull.sh [-n] [TARGET]
#     TARGET  an upstream commit or ref (default: upstream/main of the clone)
#     -n      only show what would come (the commits), change nothing
#
# The last pull is the newest tag upstream-pulled-* here; its message names the
# upstream commit ("upstream: <sha>"). The filter is deterministic: filtering
# upstream's history again must give exactly that tag's commit, else the script
# stops (the rules changed: the result would be a second history). Afterwards:
# the branch upstream fast-forwarded to the filtered TARGET, a new tag
# upstream-pulled-<date>-<sha> on it, the new commits in port/MDT_COMMIT_MAP.txt
# (Codeberg id, -, this repository's id). Merging upstream into main is a
# separate step.
#
# Environment: MDT_UPSTREAM_CLONE (default ~/bastel/github/MicroDexed-touch, a
# clone of the Codeberg fork with the remote "upstream" = positionhigh),
# MDT_UPSTREAM_WORK (scratch directory, default ~/bastel/mdt-clean/pull).
set -euo pipefail

DRY=
[ "${1:-}" = "-n" ] && { DRY=1; shift; }
TOP="$(git -C "$(dirname "$(readlink -f "$0")")" rev-parse --show-toplevel)"
CLONE="${MDT_UPSTREAM_CLONE:-$HOME/bastel/github/MicroDexed-touch}"
WORK="${MDT_UPSTREAM_WORK:-$HOME/bastel/mdt-clean/pull}"
command -v git-filter-repo > /dev/null || { echo "needs git-filter-repo" >&2; exit 1; }

# the last pull
TAG="$(git -C "$TOP" tag -l 'upstream-pulled-*' --sort=-creatordate | head -1)"
[ -n "$TAG" ] || { echo "no upstream-pulled-* tag: the last pull is unknown" >&2; exit 1; }
LAST_MDT="$(git -C "$TOP" rev-parse "$TAG^{commit}")"
LAST_UP="$(git -C "$TOP" tag -l --format='%(contents)' "$TAG" | sed -n 's/^upstream: *\([0-9a-f]\{40\}\).*/\1/p')"
[ -n "$LAST_UP" ] || { echo "$TAG: no \"upstream: <sha>\" line in its message" >&2; exit 1; }

git -C "$CLONE" fetch -q upstream
TARGET="$(git -C "$CLONE" rev-parse "${1:-upstream/main}^{commit}")"
git -C "$CLONE" merge-base --is-ancestor "$LAST_UP" "$TARGET" ||
	{ echo "$TARGET doesn't contain the last pull ($LAST_UP)" >&2; exit 1; }
COUNT="$(git -C "$CLONE" rev-list --count "$LAST_UP..$TARGET")"
echo "last pull: $TAG = ${LAST_MDT:0:8} (upstream ${LAST_UP:0:8}); target upstream ${TARGET:0:8}: $COUNT new commits"
[ "$COUNT" -gt 0 ] || exit 0
git -C "$CLONE" log --reverse --format='  %h %ad %an | %s' --date=short "$LAST_UP..$TARGET" | cut -c1-110
[ -z "$DRY" ] || exit 0

# filtered in a scratch repository: the target's and the last pull's history only
rm -rf "$WORK"
git init -q --bare "$WORK"
git -C "$WORK" fetch -q --no-tags "$CLONE" "$TARGET:refs/heads/target" "$LAST_UP:refs/heads/last"
# blobs over 1 MB: kept if in the target's tree (not release/, zip, pdf) or hand-written source
git -C "$WORK" ls-tree -r -l target | awk '$4>1000000 {print $3, $5}' | while read -r id f; do
	case "$f" in release/*|*.zip|*.ZIP|*.pdf|*.PDF) ;; *) echo "$id";; esac
done | sort -u > "$WORK/keep.txt"
git -C "$WORK" rev-list --objects target last | git -C "$WORK" cat-file \
	--batch-check='%(objecttype) %(objectname) %(objectsize) %(rest)' \
	| awk '$1=="blob" && $3>1000000 {print $2, $4}' | sort -u > "$WORK/big.txt"
awk 'NR==FNR {keep[$1]=1; next} $2 ~ /\.(cpp|c|ino|hpp)$/ {keep[$1]=1} {all[$1]=1}
     END {for (id in all) if (!keep[id]) print id}' "$WORK/keep.txt" "$WORK/big.txt" | sort -u > "$WORK/strip.txt"
(
	cd "$WORK"
	git filter-repo --force --invert-paths --path release/ --path .gitattributes \
		--path-glob '*.zip' --path-glob '*.ZIP' --path-glob '*.pdf' --path-glob '*.PDF' \
		--strip-blobs-with-ids strip.txt > /dev/null
	git filter-repo --force --to-subdirectory-filter MicroDexed-touch > /dev/null
)

# the filter must give the last pull's commit again
FLAST="$(git -C "$WORK" rev-parse last)"
[ "$FLAST" = "$LAST_MDT" ] || {
	echo "the filtered last pull is ${FLAST:0:8}, not $TAG = ${LAST_MDT:0:8}: the filter rules changed? stopped" >&2
	exit 1
}
FTARGET="$(git -C "$WORK" rev-parse target)"

# the branch upstream (fast-forward), the marker, the commit map
git -C "$TOP" fetch -q --no-tags "$WORK" "target:refs/remotes/pull/target"
if git -C "$TOP" rev-parse -q --verify refs/heads/upstream > /dev/null; then
	git -C "$TOP" merge-base --is-ancestor upstream "$FTARGET" ||
		{ echo "the branch upstream isn't an ancestor of the new ${FTARGET:0:8}: not moved" >&2; exit 1; }
fi
git -C "$TOP" update-ref refs/heads/upstream "$FTARGET"
git -C "$TOP" update-ref -d refs/remotes/pull/target
NEWTAG="upstream-pulled-$(git -C "$CLONE" log -1 --format=%cd --date=format:%Y-%m-%d "$TARGET")-${TARGET:0:8}"
git -C "$TOP" tag -a "$NEWTAG" "$FTARGET" -m "Pull of upstream MicroDexed-touch (codeberg.org/positionhigh/MicroDexed-touch) to $(git -C "$CLONE" log -1 --format='%h %s' "$TARGET"), filtered (port/tools/mdt-upstream-pull.sh)
upstream: $TARGET"

# the new commits' ids (filter-repo's map leads from the original ids to the
# last run's, across its runs); dropped ones (only removed files) left out
MAP="$TOP/port/MDT_COMMIT_MAP.txt"
git -C "$CLONE" rev-list "$LAST_UP..$TARGET" | sort > "$WORK/new.txt"
awk '$1 != "old" && $2 != "0000000000000000000000000000000000000000" {print $1, $2}' \
	"$WORK/filter-repo/commit-map" | sort | join - "$WORK/new.txt" | while read -r up new; do
	grep -q "^$up " "$MAP" || echo "$up - $new"
done >> "$MAP"
echo "upstream: ${FTARGET:0:8} ($COUNT upstream commits on ${LAST_MDT:0:8}); tag $NEWTAG; $MAP updated"
echo "next: merge upstream into main (git merge upstream), build, tests"
