# A server that does not answer makes the client give up after the reply timeout with exit 3,
# and the client removes its reply FIFO. The server then copes with the request it gets late.
. "$(dirname "$0")/../lib.sh"

start_server
kill -STOP "$SERVER_PID"

run_client "$IPC" list
expect_error 3
expect_no_ipc_files "$IPC@reply."

kill -CONT "$SERVER_PID"
sleep 0.3
run_client "$IPC" create user_events
expect_exit 0

stop_server INT
[ "$SERVER_CODE" -eq 0 ] || fail "server exited with $SERVER_CODE after SIGINT, expected 0"
expect_no_ipc_files "$IPC"
