# SIGINT or SIGTERM stops a producer with exit 0 once its last message is confirmed, and with exit 3
# when no reply to it comes (PROTOCOL.md section 4, "Produce").
. "$(dirname "$0")/../lib.sh"

start_server
run_client "$IPC" create user_events
expect_exit 0

# Descriptor 9 keeps the producer's stdin open, so only the signal can end it.
records="$E2E_TMP/records"
mkfifo "$records"
exec 9<>"$records"

start_producer() {
    CMD="client $IPC produce user_events, $1"
    OUT_FILE="$E2E_TMP/client.out"
    ERR_FILE="$E2E_TMP/client.err"
    background "$CLIENT_BIN" "$IPC" produce user_events >"$OUT_FILE" 2>"$ERR_FILE" <"$records"
    PRODUCER_PID=$BG_PID
    E2E_SERVERS="$E2E_SERVERS $PRODUCER_PID"   # so the cleanup stops it if a check fails
}

wait_for_producer() {
    CODE=0
    wait_with_limit "$PRODUCER_PID" "$CLIENT_TIME_LIMIT" || CODE=$?
}

wait_for_request() {
    local ticks=40
    while [ ! -p "$IPC@reply.$PRODUCER_PID" ] && [ "$ticks" -gt 0 ]; do
        sleep 0.05
        ticks=$((ticks - 1))
    done
    [ -p "$IPC@reply.$PRODUCER_PID" ] || fail "$CMD: it sent no request"
}

for signal in INT TERM; do
    start_producer "SIG$signal while it waits for input"
    # The second line is cut short: it must be dropped, not reported.
    printf 'a:1\nhalf a li' >&9
    sleep 0.5
    kill -0 "$PRODUCER_PID" 2>/dev/null || fail "$CMD: it did not wait for more input"
    kill -"$signal" "$PRODUCER_PID"
    wait_for_producer
    expect_exit 0
    expect_no_stdout
done

kill -STOP "$SERVER_PID"
start_producer "SIGINT before a late reply"
wait_for_request
kill -INT "$PRODUCER_PID"
sleep 0.5
kill -CONT "$SERVER_PID"
wait_for_producer
expect_exit 0

kill -STOP "$SERVER_PID"
start_producer "SIGINT and no reply"
wait_for_request
kill -INT "$PRODUCER_PID"
wait_for_producer
expect_error 3
kill -CONT "$SERVER_PID"

expect_no_ipc_files "$IPC@reply."
stop_server INT
