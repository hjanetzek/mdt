#!/bin/sh
# CI: start a package builder's workflow for this commit (repository_dispatch)
# and wait for its run, failing with it. The builders (hjanetzek/nura-builds:
# postmarketOS, hjanetzek/arch-builds: Arch Linux) take the same events:
# mdt-testing (testing-* branches: signed packages into their separate
# testing repositories) and mdt-release (main: a package into their main
# repository when the packaging's pkgver/pkgrel is newer than their recipe's,
# else nothing to do). Their runs are titled "<event> <sha>".
#   port/ci/dispatch.sh REPO EVENT [ARCHES]     e.g. hjanetzek/nura-builds mdt-release
# Environment: TOKEN (fine-grained, for REPO: Contents read and write for the
# dispatch, Actions read for the run), GITHUB_SHA, GITHUB_STEP_SUMMARY (optional).
set -e
NB="$1"
EVENT="$2"
ARCHES="${3:-}"
SUMMARY="${GITHUB_STEP_SUMMARY:-/dev/null}"
if [ -z "$TOKEN" ]; then
	echo "::notice::no token for $NB: no $EVENT there"
	exit 0
fi
payload='{"ref":"'"$GITHUB_SHA"'"'${ARCHES:+',"arches":"'"$ARCHES"'"'}'}'
t0=$(date -u +%Y-%m-%dT%H:%M:%SZ)
resp="$(mktemp)"
code=$(curl -sS -o "$resp" -w '%{http_code}' -X POST -H "Authorization: Bearer $TOKEN" \
	-H "Accept: application/vnd.github+json" "https://api.github.com/repos/$NB/dispatches" \
	-d '{"event_type":"'"$EVENT"'","client_payload":'"$payload"'}')
if [ "$code" != 204 ]; then
	echo "::error::$NB dispatch: HTTP $code (the token needs Contents: read and write on $NB)"
	cat "$resp"
	exit 1
fi

# its run: titled "<event> <sha>" (the builders' run-name)
export GH_TOKEN="$TOKEN"
run=
for i in $(seq 36); do
	sleep 10
	run=$(gh run list -R "$NB" --workflow "$EVENT.yml" --event repository_dispatch --created ">=$t0" \
		--json databaseId,displayTitle \
		--jq '[.[] | select(.displayTitle | contains("'"$GITHUB_SHA"'"))][0].databaseId // empty') || true
	[ -z "$run" ] || break
done
[ -n "$run" ] || { echo "::error::no $NB $EVENT run for $GITHUB_SHA found (the token needs Actions: read)"; exit 1; }
url="https://github.com/$NB/actions/runs/$run"
echo "$NB $EVENT for $GITHUB_SHA: $url" | tee -a "$SUMMARY"
if ! gh run watch "$run" -R "$NB" --exit-status --interval 30 > /dev/null; then
	echo "::error::$NB $EVENT failed: $url"
	gh run view "$run" -R "$NB" --log-failed | tail -60 || true
	exit 1
fi
echo "$NB $EVENT done: $url" >> "$SUMMARY"
