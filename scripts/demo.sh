#!/usr/bin/env bash
# Walks the subject's example (VIII.3) with ./server and ./client and shows, step by step, what
# works (✓), what is not implemented yet (TODO) and what is broken (✗). For people, not for CI:
# it always exits 0, and `make e2e` is what checks the output exactly.
# Usage: make demo
#
# Uses the e2e helpers for time limits and cleanup: on any exit, the server and the consumer are
# stopped and their IPC files removed.

. "$(dirname "$0")/../tests/e2e/lib.sh"

indent() { sed -e 's/^/       /' "$@"; }

# Prints the result of the last program run (CODE, OUT_FILE, ERR_FILE) under the title $1.
report() {
    case $CODE in
    0)  echo "✓    $1"; indent "$OUT_FILE" ;;
    70) echo "TODO $1"; indent "$ERR_FILE" ;;   # 70: a stub (#79)
    *)  echo "✗    $1 (exit $CODE)"; indent "$OUT_FILE" "$ERR_FILE" ;;
    esac
}

# --- server ------------------------------------------------------------------------------------

# Not start_server: it ends the script when the server prints no IPC path, and the demo goes on.
OUT_FILE="$E2E_TMP/server.out"
ERR_FILE="$E2E_TMP/server.err"
background "$SERVER_BIN" >"$OUT_FILE" 2>"$ERR_FILE" </dev/null
SERVER_PID=$BG_PID
E2E_SERVERS="$E2E_SERVERS $SERVER_PID"

ticks=$((SERVER_TIME_LIMIT * 10))
while [ "$(wc -l <"$OUT_FILE")" -lt 1 ] && kill -0 "$SERVER_PID" 2>/dev/null && [ "$ticks" -gt 0 ]; do
    sleep 0.1
    ticks=$((ticks - 1))
done

IPC=$(head -n 1 "$OUT_FILE")
if [ -p "$IPC" ]; then
    E2E_IPCS="$E2E_IPCS $IPC"
    CODE=0
    report "./server"
else
    CODE=0
    kill -0 "$SERVER_PID" 2>/dev/null || wait "$SERVER_PID" || CODE=$?
    [ "$CODE" -ne 0 ] || CODE=1   # still running or exited 0, but no FIFO at the printed path
    report "./server"
    IPC="$E2E_TMP/no-server"
    echo "       (no server: the client steps run against $IPC)"
fi

# --- topics ------------------------------------------------------------------------------------

run_client "$IPC" create user_events
report "./client \$IPC create user_events"
run_client "$IPC" create orders
report "./client \$IPC create orders"
run_client "$IPC" list
report "./client \$IPC list"

# --- subscribe, in the background as in the subject ---------------------------------------------

CONSUMER_OUT="$E2E_TMP/consumer.out"
CONSUMER_ERR="$E2E_TMP/consumer.err"
background "$CLIENT_BIN" "$IPC" subscribe user_events client0 --prefix user.create \
    >"$CONSUMER_OUT" 2>"$CONSUMER_ERR" </dev/null
CONSUMER_PID=$BG_PID
# Listed with the servers, so the cleanup on exit stops it too.
E2E_SERVERS="$E2E_SERVERS $CONSUMER_PID"

ticks=20   # 2 s to print "subscribed to user_events" or to exit
while [ ! -s "$CONSUMER_OUT" ] && kill -0 "$CONSUMER_PID" 2>/dev/null && [ "$ticks" -gt 0 ]; do
    sleep 0.1
    ticks=$((ticks - 1))
done

OUT_FILE=$CONSUMER_OUT
ERR_FILE=$CONSUMER_ERR
CODE=0   # still running counts as working: a consumer runs until the server shuts down
kill -0 "$CONSUMER_PID" 2>/dev/null || wait "$CONSUMER_PID" || CODE=$?
report "./client \$IPC subscribe user_events client0 --prefix user.create &"

# --- produce -------------------------------------------------------------------------------------

CLIENT_STDIN="$E2E_TMP/records"
cat >"$CLIENT_STDIN" <<'EOF'
user.create:{"user":"reach","age":25}
user.update:{"user":"norminet","age":42}
user.delete:{"user":"froz","age":24}
user.create:{"user":"moulinette","age":1337}
EOF
run_client "$IPC" produce user_events
report "./client \$IPC produce user_events   (4 records on stdin)"
unset CLIENT_STDIN

if kill -0 "$CONSUMER_PID" 2>/dev/null; then
    sleep 1   # time to deliver and commit, so info below shows offset 4
    echo "     the consumer printed (expected: the two user.create records):"
    indent "$CONSUMER_OUT"
fi

# --- info ----------------------------------------------------------------------------------------

run_client "$IPC" info client0
report "./client \$IPC info client0"

# --- shutdown ------------------------------------------------------------------------------------

if kill -0 "$SERVER_PID" 2>/dev/null; then
    kill -INT "$SERVER_PID"
    code=0
    wait_with_limit "$SERVER_PID" "$SERVER_TIME_LIMIT" || code=$?
    if [ "$code" -eq 0 ]; then
        echo "✓    server stopped by SIGINT"
    else
        echo "✗    server stopped by SIGINT (exit $code, 124 = still running, killed)"
    fi
    if kill -0 "$CONSUMER_PID" 2>/dev/null; then
        code=0
        wait_with_limit "$CONSUMER_PID" "$SERVER_TIME_LIMIT" || code=$?
        if [ "$code" -eq 0 ]; then
            echo "✓    consumer exited 0 after the server's shutdown"
        else
            echo "✗    consumer after the server's shutdown (exit $code, 124 = still running, killed)"
        fi
    fi
    left=$(ls -d "$IPC"* 2>/dev/null)
    if [ -z "$left" ]; then
        echo "✓    no IPC file left"
    else
        echo "✗    IPC files left:"
        echo "$left" | indent
    fi
fi

exit 0
