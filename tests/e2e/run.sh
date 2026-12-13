#!/usr/bin/env bash
# Runs the end-to-end scenarios in scenarios/ (all of them, or the ones named) and prints a summary.
# Usage: tests/e2e/run.sh [scenario ...]        e.g. tests/e2e/run.sh create_topic
#
# A scenario listed in expected_failures waits for an issue that is not merged yet: its failure is
# reported as XFAIL and does not fail the run. Once it passes, the run fails with XPASS, so the
# PR that makes it pass also removes it from the list.

set -u
cd "$(dirname "$0")"

SCENARIO_TIME_LIMIT=${SCENARIO_TIME_LIMIT:-60}

expected_to_fail() {
    grep -q "^$1\([[:space:]]\|\$\)" expected_failures
}

if [ $# -gt 0 ]; then
    names="$*"
else
    names=$(ls scenarios | sed -n 's/\.sh$//p')
fi

pass=0 fail=0 xfail=0 xpass=0
log=$(mktemp "${TMPDIR:-/tmp}/treenity-e2e-log.XXXXXX")
trap 'rm -f "$log"' EXIT

for name in $names; do
    [ -f "scenarios/$name.sh" ] || { echo "no scenario named '$name'" >&2; exit 1; }
    # Each scenario runs in its own process group (set -m), so a scenario that hangs is killed
    # together with every server and client it started.
    set -m
    bash "scenarios/$name.sh" >"$log" 2>&1 &
    pid=$!
    set +m
    ticks=$((SCENARIO_TIME_LIMIT * 10))
    while kill -0 "$pid" 2>/dev/null && [ "$ticks" -gt 0 ]; do
        sleep 0.1
        ticks=$((ticks - 1))
    done
    if kill -0 "$pid" 2>/dev/null; then
        kill -KILL -- "-$pid" 2>/dev/null
        wait "$pid" 2>/dev/null
        echo "FAIL: scenario still running after ${SCENARIO_TIME_LIMIT}s, killed" >>"$log"
        code=124
    else
        code=0
        wait "$pid" || code=$?
    fi
    if expected_to_fail "$name"; then
        if [ "$code" -eq 0 ]; then
            echo "XPASS $name: passes now, remove it from tests/e2e/expected_failures"
            xpass=$((xpass + 1))
        else
            echo "XFAIL $name ($(grep '^FAIL:' "$log" | head -n 1 | sed 's/^FAIL: //'))"
            xfail=$((xfail + 1))
        fi
    elif [ "$code" -eq 0 ]; then
        echo "PASS  $name"
        pass=$((pass + 1))
    else
        echo "FAIL  $name"
        sed -e 's/^/      /' "$log"
        fail=$((fail + 1))
    fi
done

echo
echo "e2e: $pass passed, $fail failed, $xfail expected failures, $xpass unexpectedly passed"
[ "$fail" -eq 0 ] && [ "$xpass" -eq 0 ]
