#!/bin/sh
# CI: start a nura-builds workflow for this commit (repository_dispatch) and
# wait for its run, failing with it: mdt-testing (testing-* branches: signed
# packages into nura-builds' mdt-testing repository) or mdt-release (main:
# a package into nura-builds' main repository when port/packaging/alpine/
# APKBUILD's pkgver/pkgrel is newer than its recipe's, else nothing to do).
#   port/ci/nura-dispatch.sh EVENT [ARCHES]     EVENT: mdt-testing | mdt-release
# Environment: TOKEN (fine-grained, hjanetzek/nura-builds: Contents read and
# write for the dispatch, Actions read for the run), GITHUB_SHA,
# GITHUB_STEP_SUMMARY (optional).
set -e
EVENT="$1"
ARCHES="${2:-}"
NB=hjanetzek/nura-builds
SUMMARY="${GITHUB_STEP_SUMMARY:-/dev/null}"
if [ -z "$TOKEN" ]; then
	echo "::notice::NURA_DISPATCH_TOKEN not set: no nura-builds $EVENT"
	exit 0
fi
payload='{"ref":"'"$GITHUB_SHA"'"'${ARCHES:+',"arches":"'"$ARCHES"'"'}'}'
t0=$(date -u +%Y-%m-%dT%H:%M:%SZ)
resp="$(mktemp)"
code=$(curl -sS -o "$resp" -w '%{http_code}' -X POST -H "Authorization: Bearer $TOKEN" \
	-H "Accept: application/vnd.github+json" "https://api.github.com/repos/$NB/dispatches" \
	-d '{"event_type":"'"$EVENT"'","client_payload":'"$payload"'}')
if [ "$code" != 204 ]; then
	echo "::error::nura-builds dispatch: HTTP $code (the token needs Contents: read and write on $NB)"
	cat "$resp"
	exit 1
fi

# its run: titled "<event> <sha>" (nura-builds' run-name)
export GH_TOKEN="$TOKEN"
run=
for i in $(seq 36); do
	sleep 10
	run=$(gh run list -R "$NB" --workflow "$EVENT.yml" --event repository_dispatch --created ">=$t0" \
		--json databaseId,displayTitle \
		--jq '[.[] | select(.displayTitle | contains("'"$GITHUB_SHA"'"))][0].databaseId // empty') || true
	[ -z "$run" ] || break
done
[ -n "$run" ] || { echo "::error::no nura-builds $EVENT run for $GITHUB_SHA found (the token needs Actions: read)"; exit 1; }
url="https://github.com/$NB/actions/runs/$run"
echo "nura-builds $EVENT for $GITHUB_SHA: $url" | tee -a "$SUMMARY"
if ! gh run watch "$run" -R "$NB" --exit-status --interval 30 > /dev/null; then
	echo "::error::nura-builds $EVENT failed: $url"
	gh run view "$run" -R "$NB" --log-failed | tail -60 || true
	exit 1
fi
echo "nura-builds $EVENT done: $url" >> "$SUMMARY"
