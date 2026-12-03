#!/bin/sh
# A worktree of the repo with its submodules as worktrees of the main
# checkout's submodule repos (no clones: commits land in the main repos,
# about 200 MB plus the builds). For agents and parallel work.
#   worktree.sh add NAME [BASE]   .claude/worktrees/NAME: the repo on a new
#                                 branch NAME from BASE (default main; MDT is
#                                 its directory MicroDexed-touch/), the
#                                 submodules and circle-stdlib/libs/circle
#                                 detached at the recorded commits
#   worktree.sh remove NAME       the worktrees (uncommitted changes are lost:
#                                 checked first), not the branches
#   worktree.sh list
# Builds and tests in a worktree: its own port/host/build; tests on another
# control port (MDT_TEST_PORT=5120 port/tests/host/run.sh).
set -e
MAIN="$(git -C "$(dirname "$(readlink -f "$0")")" rev-parse --show-toplevel)"
# from a worktree: the main checkout
MAIN="$(dirname "$(git -C "$MAIN" rev-parse --path-format=absolute --git-common-dir)")"
SUBS="arduino_midi_library circle-stdlib teensy-audio"
NESTED="circle-stdlib/libs/circle"

usage() { sed -n '2,15p' "$0" >&2; exit 1; }

case "$1" in
add)
	NAME="$2"; BASE="${3:-main}"
	[ -n "$NAME" ] || usage
	WT="$MAIN/.claude/worktrees/$NAME"
	[ -e "$WT" ] && { echo "$WT exists" >&2; exit 1; }
	git -C "$MAIN" worktree add -q "$WT" -b "$NAME" "$BASE"
	for s in $SUBS; do
		commit="$(git -C "$WT" ls-tree HEAD "$s" | awk '{print $3}')"
		rmdir "$WT/$s"
		git -C "$MAIN/$s" worktree add -q --detach "$WT/$s" "$commit"
	done
	for n in $NESTED; do
		parent="${n%%/*}"; path="${n#*/}"
		commit="$(git -C "$WT/$parent" ls-tree HEAD "$path" | awk '{print $3}')"
		rmdir "$WT/$n"
		git -C "$MAIN/$n" worktree add -q --detach "$WT/$n" "$commit"
	done
	echo "$WT: on $NAME (from $BASE)"
	;;
remove)
	NAME="$2"
	[ -n "$NAME" ] || usage
	WT="$MAIN/.claude/worktrees/$NAME"
	[ -d "$WT" ] || { echo "no $WT" >&2; exit 1; }
	dirty=""
	for d in . $SUBS $NESTED; do
		[ -e "$WT/$d/.git" ] || continue
		# build output is untracked: only tracked changes count
		[ -z "$(git -C "$WT/$d" status --porcelain --untracked-files=no)" ] || dirty="$dirty $d"
	done
	[ -z "$dirty" ] || { echo "uncommitted changes in:$dirty" >&2; exit 1; }
	for n in $NESTED; do
		[ -e "$WT/$n/.git" ] && git -C "$MAIN/$n" worktree remove --force "$WT/$n"
	done
	for d in $SUBS; do
		[ -e "$WT/$d/.git" ] && git -C "$MAIN/$d" worktree remove --force "$WT/$d"
	done
	git -C "$MAIN" worktree remove --force "$WT"
	echo "removed $WT (the branches stay)"
	;;
list)
	git -C "$MAIN" worktree list
	;;
*)
	usage
	;;
esac
