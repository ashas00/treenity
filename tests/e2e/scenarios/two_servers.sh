# Two servers run side by side without interfering (subject VI.7).
. "$(dirname "$0")/../lib.sh"

start_server
first_pid=$SERVER_PID first_ipc=$IPC
start_server
second_pid=$SERVER_PID second_ipc=$IPC
[ "$first_ipc" != "$second_ipc" ] || fail "both servers use $first_ipc"

run_client "$first_ipc" create first_topic
expect_exit 0
run_client "$second_ipc" create second_topic
expect_exit 0

run_client "$first_ipc" list
expect_stdout "first_topic"
run_client "$second_ipc" list
expect_stdout "second_topic"

stop_server INT "$first_pid"
expect_no_ipc_files "$first_ipc"
run_client "$second_ipc" list
expect_stdout "second_topic"
stop_server INT "$second_pid"
