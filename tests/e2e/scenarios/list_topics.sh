# `list` prints the topics on one line, comma-separated, in creation order (subject VIII.3).
. "$(dirname "$0")/../lib.sh"

start_server
run_client "$IPC" list
expect_exit 0
expect_stdout ""   # no topics yet: one empty line (PROTOCOL.md section 4)

run_client "$IPC" create user_events
expect_exit 0
run_client "$IPC" create orders
expect_exit 0

run_client "$IPC" list
expect_exit 0
expect_stdout "user_events,orders"

stop_server INT
