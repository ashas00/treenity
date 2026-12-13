# `create` confirms a new topic and refuses an existing one with exit 2 (subject VIII.1, VIII.4).
. "$(dirname "$0")/../lib.sh"

start_server

run_client "$IPC" create user_events
expect_exit 0
expect_stdout "topic created"

run_client "$IPC" create user_events
expect_error 2

stop_server INT
