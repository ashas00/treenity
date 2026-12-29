# Helpers for end-to-end scenarios. A scenario sources this file, then calls the functions below.
# The first failed check prints what ran, what was expected and what came, and ends the scenario
# with exit 1. Servers the scenario started are stopped, and their IPC files removed, on any exit.
#
# Written for bash 3.2, the version macOS ships: no associative arrays, no `wait -n`, and no
# `timeout` command (it is not on macOS), so time limits are done by polling.

set -u

E2E_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
SERVER_BIN=${SERVER_BIN:-$E2E_ROOT/server}
CLIENT_BIN=${CLIENT_BIN:-$E2E_ROOT/client}
E2E_TMP=$(mktemp -d "${TMPDIR:-/tmp}/treenity-e2e.XXXXXX")

# How long a client may run before the harness kills it, in seconds. Longer than the 2 s reply
# timeout, so a client that waits for a reply and gives up in time is not killed first.
CLIENT_TIME_LIMIT=${CLIENT_TIME_LIMIT:-6}
# How long a server may take to print its IPC path, or to exit after a signal (the subject allows 5 s).
SERVER_TIME_LIMIT=${SERVER_TIME_LIMIT:-6}

# Background jobs of a non-interactive shell start with SIGINT and SIGQUIT ignored, and a program
# may not notice. The evaluator starts `./server &` from an interactive shell, where they are not
# ignored. Job control (`set -m`) gives our background jobs the same start: use background for that.
background() {
    set -m
    "$@" &
    BG_PID=$!
    set +m
}

E2E_SERVERS=""   # space-separated PIDs of the servers this scenario started
E2E_IPCS=""      # space-separated IPC paths they printed

# --- failing ----------------------------------------------------------------------------------

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

# Prints a file so that invisible characters show: a missing newline or an extra space is the
# usual reason why output that looks right does not match.
show_bytes() {
    if [ -s "$1" ]; then
        od -c "$1" | sed -e 's/^/    /' | head -n 12
    else
        echo "    (empty)"
    fi
}

# --- waiting ------------------------------------------------------------------------------------

# Waits until process $1 ends, at most $2 seconds; kills it with SIGKILL if it takes longer.
# Returns the exit code of the process, or 124 if it had to be killed. Only for our own children.
wait_with_limit() {
    local pid=$1 ticks=$(($2 * 10))
    while kill -0 "$pid" 2>/dev/null; do
        if [ "$ticks" -le 0 ]; then
            kill -CONT "$pid" 2>/dev/null
            kill -KILL "$pid" 2>/dev/null
            wait "$pid" 2>/dev/null
            return 124
        fi
        sleep 0.1
        ticks=$((ticks - 1))
    done
    wait "$pid"
}

# --- server -------------------------------------------------------------------------------------

# Starts a server and waits for the IPC path on its stdout. Sets SERVER_PID and IPC, and keeps the
# server's stdout in SERVER_OUT. The server's stdout is a file, so the path only arrives if the
# server flushes it, as it must when a test program reads it through a pipe.
start_server() {
    SERVER_OUT="$E2E_TMP/server.$RANDOM.out"
    background "$SERVER_BIN" >"$SERVER_OUT" 2>"$SERVER_OUT.err" </dev/null
    SERVER_PID=$BG_PID
    E2E_SERVERS="$E2E_SERVERS $SERVER_PID"
    IPC=""

    local ticks=$((SERVER_TIME_LIMIT * 10))
    while [ "$(wc -l <"$SERVER_OUT")" -lt 1 ]; do
        if ! kill -0 "$SERVER_PID" 2>/dev/null; then
            local code=0
            wait "$SERVER_PID" || code=$?
            echo "server stdout:" >&2; show_bytes "$SERVER_OUT" >&2
            echo "server stderr:" >&2; sed -e 's/^/    /' "$SERVER_OUT.err" >&2
            fail "server exited with code $code before it printed its IPC path"
        fi
        if [ "$ticks" -le 0 ]; then
            echo "server stdout so far:" >&2; show_bytes "$SERVER_OUT" >&2
            fail "server printed no complete line within ${SERVER_TIME_LIMIT}s (is stdout flushed?)"
        fi
        sleep 0.1
        ticks=$((ticks - 1))
    done

    IPC=$(head -n 1 "$SERVER_OUT")
    [ -p "$IPC" ] || fail "server printed '$IPC', but there is no FIFO at that path"
    # Only a path that is a FIFO is cleaned up later, so a wrong line cannot make cleanup delete other files.
    E2E_IPCS="$E2E_IPCS $IPC"
}

# Sends signal $1 to server $2 (default: the last one started) and waits until it exits.
# Sets SERVER_CODE; fails if the server does not exit within SERVER_TIME_LIMIT.
stop_server() {
    local signal=$1 pid=${2:-$SERVER_PID}
    kill -"$signal" "$pid" 2>/dev/null || fail "server $pid is not running, cannot send SIG$signal"
    SERVER_CODE=0
    wait_with_limit "$pid" "$SERVER_TIME_LIMIT" || SERVER_CODE=$?
    [ "$SERVER_CODE" -ne 124 ] || fail "server did not exit within ${SERVER_TIME_LIMIT}s of SIG$signal"
}

# --- client -------------------------------------------------------------------------------------

# Runs the client with the given arguments and a time limit. Sets CMD, CODE, OUT_FILE and ERR_FILE.
# stdin is CLIENT_STDIN if set, otherwise empty.
run_client() {
    CMD="client $*"
    OUT_FILE="$E2E_TMP/client.out"
    ERR_FILE="$E2E_TMP/client.err"
    background "$CLIENT_BIN" "$@" >"$OUT_FILE" 2>"$ERR_FILE" <"${CLIENT_STDIN:-/dev/null}"
    CODE=0
    wait_with_limit "$BG_PID" "$CLIENT_TIME_LIMIT" || CODE=$?
}

# --- checks -------------------------------------------------------------------------------------

# The last client exited with code $1.
expect_exit() {
    [ "$CODE" -eq 124 ] && fail "$CMD: still running after ${CLIENT_TIME_LIMIT}s, killed (expected exit $1)"
    if [ "$CODE" -ne "$1" ]; then
        echo "stderr:" >&2; sed -e 's/^/    /' "$ERR_FILE" >&2
        fail "$CMD: exit code $CODE, expected $1"
    fi
}

# The last client printed exactly these lines on stdout, each ending in a newline.
expect_stdout() {
    local expected="$E2E_TMP/expected.out"
    printf '%s\n' "$@" >"$expected"
    if ! cmp -s "$expected" "$OUT_FILE"; then
        echo "expected stdout:" >&2; show_bytes "$expected" >&2
        echo "actual stdout:" >&2; show_bytes "$OUT_FILE" >&2
        fail "$CMD: wrong stdout"
    fi
}

expect_no_stdout() {
    if [ -s "$OUT_FILE" ]; then
        echo "stdout:" >&2; show_bytes "$OUT_FILE" >&2
        fail "$CMD: printed on stdout, expected nothing (errors go to stderr)"
    fi
}

expect_stderr() {
    [ -s "$ERR_FILE" ] || fail "$CMD: no message on stderr"
}

# Exits with the code given, and an error message on stderr and nothing on stdout.
expect_error() {
    expect_exit "$1"
    expect_no_stdout
    expect_stderr
}

# No path that starts with $1 exists: the main FIFO, the lock file, reply and consumer FIFOs.
expect_no_ipc_files() {
    local left
    left=$(ls -d "$1"* 2>/dev/null)
    if [ -n "$left" ]; then
        echo "$left" | sed -e 's/^/    /' >&2
        fail "IPC files left behind for $1"
    fi
}

# --- cleanup ------------------------------------------------------------------------------------

# Stops what the scenario left running and removes its files, so a failed scenario does not leave
# servers or FIFOs behind for the next one. Checks were already made by then.
e2e_cleanup() {
    local code=$? pid ipc
    for pid in $E2E_SERVERS; do
        kill -CONT "$pid" 2>/dev/null
        kill -KILL "$pid" 2>/dev/null
        wait "$pid" 2>/dev/null
    done
    for ipc in $E2E_IPCS; do
        rm -f "$ipc" "$ipc"@* "$ipc".* 2>/dev/null
    done
    # A sanitizer reports a data race or a memory error on the program's stderr. For a server that
    # is a file no check reads, so without this the scenario would pass.
    if grep -q -E 'Sanitizer|runtime error:' "$E2E_TMP"/*.err 2>/dev/null; then
        grep -h -A 15 -E 'Sanitizer|runtime error:' "$E2E_TMP"/*.err | head -n 40 >&2
        echo "FAIL: a sanitizer reported an error (above)" >&2
        code=1
    fi
    rm -rf "$E2E_TMP"
    exit "$code"
}
trap e2e_cleanup EXIT
trap 'exit 130' INT TERM
