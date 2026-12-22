# SIGINT or SIGTERM while a client waits for its reply: it exits 3, as nothing was confirmed, and
# removes its reply FIFO (PROTOCOL.md section 4).
. "$(dirname "$0")/../lib.sh"

start_server
kill -STOP "$SERVER_PID"

for signal in INT TERM; do
    CMD="client $IPC list, stopped by SIG$signal"
    OUT_FILE="$E2E_TMP/client.out"
    ERR_FILE="$E2E_TMP/client.err"
    background "$CLIENT_BIN" "$IPC" list >"$OUT_FILE" 2>"$ERR_FILE" </dev/null
    E2E_SERVERS="$E2E_SERVERS $BG_PID"   # so the cleanup stops it if a check fails
    ticks=20
    while [ ! -p "$IPC@reply.$BG_PID" ] && [ "$ticks" -gt 0 ]; do
        sleep 0.05
        ticks=$((ticks - 1))
    done
    [ -p "$IPC@reply.$BG_PID" ] || fail "$CMD: it never made its reply FIFO"
    kill -"$signal" "$BG_PID"
    CODE=0
    wait_with_limit "$BG_PID" "$CLIENT_TIME_LIMIT" || CODE=$?
    expect_error 3
    expect_no_ipc_files "$IPC@reply."
done

kill -CONT "$SERVER_PID"
stop_server INT
