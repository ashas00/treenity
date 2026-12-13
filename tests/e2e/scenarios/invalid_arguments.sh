# Bad arguments exit 1 before the client talks to the server. The server is stopped (SIGSTOP)
# during the checks: a client that sent a request anyway would time out and exit 3 instead.
. "$(dirname "$0")/../lib.sh"

start_server
kill -STOP "$SERVER_PID"

long_name=abcdefghijklmnopqrstuvwxyz0123456   # 33 characters, one over the limit

run_client
expect_error 1
run_client "$IPC"
expect_error 1
run_client "$IPC" frobnicate
expect_error 1
run_client "$IPC" create
expect_error 1
run_client "$IPC" create two words
expect_error 1
run_client "$IPC" create 'bad/name'
expect_error 1
run_client "$IPC" create "$long_name"
expect_error 1
run_client "$IPC" list extra
expect_error 1
run_client "$IPC" info 'bad name'
expect_error 1
run_client "$IPC" produce
expect_error 1
run_client "$IPC" subscribe user_events
expect_error 1
run_client "$IPC" subscribe user_events client0 --offset minus-one
expect_error 1
run_client "$IPC" subscribe user_events client0 --prefix
expect_error 1

kill -CONT "$SERVER_PID"
stop_server INT
