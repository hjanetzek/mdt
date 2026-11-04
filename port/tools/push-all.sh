#!/bin/sh
# Push the current state of the project's repositories to your forks: the
# current branch of each to its remote "origin", submodules before the
# repositories that point to them (so every recorded submodule commit is on
# its remote). Only remotes whose push URL is one of your forks (FORK_OWNER
# in devkit.conf, default hjanetzek) are pushed; others (e.g. an upstream
# project as origin) are skipped, never pushed.
#   push-all.sh [-n]          -n: show what would be pushed
set -e
. "$(dirname "$(readlink -f "$0")")/devkit.sh"
FORK_OWNER="${MDT_FORK_OWNER:-${FORK_OWNER:-hjanetzek}}"
ROOT="$PORT/.."
DRY=
[ "${1:-}" = "-n" ] && DRY=1

# the order matters: a submodule before its parent
REPOS="circle-stdlib/libs/circle circle-stdlib MicroDexed-touch teensy-audio arduino_midi_library ."

for repo in $REPOS; do
	dir="$ROOT/$repo"
	name="$(basename "$(cd "$dir" && pwd)")"
	[ -d "$dir/.git" ] || [ -f "$dir/.git" ] || { echo "$name: not a repository, skipped"; continue; }

	branch="$(git -C "$dir" branch --show-current)"
	if [ -z "$branch" ]; then
		echo "$name: detached HEAD, skipped (check out the port branch first)"
		continue
	fi
	url="$(git -C "$dir" remote get-url --push origin 2>/dev/null || true)"
	case "$url" in
	*[:/]"$FORK_OWNER"/*) ;;
	*)
		echo "$name: origin is not one of your forks ($url), skipped"
		continue
		;;
	esac

	if [ -n "$(git -C "$dir" status --porcelain --untracked-files=no --ignore-submodules=dirty)" ]; then
		echo "$name: has uncommitted changes (not pushed)"
	fi

	git -C "$dir" fetch -q origin "$branch" 2>/dev/null || true
	if git -C "$dir" rev-parse -q --verify "origin/$branch" >/dev/null; then
		ahead="$(git -C "$dir" rev-list --count "origin/$branch..HEAD")"
		behind="$(git -C "$dir" rev-list --count "HEAD..origin/$branch")"
	else
		ahead="new branch"
		behind=0
	fi
	if [ "$behind" != 0 ]; then
		echo "$name: $branch is $behind commit(s) behind origin, skipped (pull or rebase first)"
		continue
	fi
	if [ "$ahead" = 0 ]; then
		echo "$name: $branch is up to date"
		continue
	fi

	if [ -n "$DRY" ]; then
		echo "$name: would push $branch ($ahead) to $url"
	else
		git -C "$dir" push -q origin "HEAD:refs/heads/$branch"
		echo "$name: pushed $branch ($ahead) to $url"
	fi
done
