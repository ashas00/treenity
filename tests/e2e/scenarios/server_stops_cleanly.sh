# SIGINT and SIGTERM stop the server with exit 0, and it removes all its IPC files (subject VI.8).
. "$(dirname "$0")/../lib.sh"

for signal in INT TERM; do
    start_server
    run_client "$IPC" create user_events
    stop_server "$signal"
    [ "$SERVER_CODE" -eq 0 ] || fail "server exited with $SERVER_CODE after SIG$signal, expected 0"
    expect_no_ipc_files "$IPC"
done
