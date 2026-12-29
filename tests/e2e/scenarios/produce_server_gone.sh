# A server that goes away while a producer runs is a disconnection: exit 3 at the next message, not
# the exit 1 of a server that was never there (PROTOCOL.md section 4, "Client exit codes").
. "$(dirname "$0")/../lib.sh"

records="$E2E_TMP/records"
mkfifo "$records"
exec 9<>"$records"

for signal in INT KILL; do
    start_server
    run_client "$IPC" create user_events
    expect_exit 0

    CMD="client $IPC produce user_events, server stopped by SIG$signal"
    background "$CLIENT_BIN" "$IPC" produce user_events >"$OUT_FILE" 2>"$ERR_FILE" <"$records"
    producer_pid=$BG_PID
    E2E_SERVERS="$E2E_SERVERS $producer_pid"   # so the cleanup stops it if a check fails
    printf 'a:1\n' >&9
    sleep 0.5
    kill -0 "$producer_pid" 2>/dev/null || fail "$CMD: the producer ended before the server did"

    stop_server "$signal"
    printf 'b:2\n' >&9
    CODE=0
    wait_with_limit "$producer_pid" "$CLIENT_TIME_LIMIT" || CODE=$?
    expect_error 3
done
