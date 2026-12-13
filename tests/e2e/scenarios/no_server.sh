# An IPC path with no server behind it is an invalid IPC identifier: exit 1 (subject VIII.4).
. "$(dirname "$0")/../lib.sh"

run_client "$E2E_TMP/no-such-server" list
expect_error 1

touch "$E2E_TMP/not-a-fifo"
run_client "$E2E_TMP/not-a-fifo" list
expect_error 1

run_client "$E2E_TMP/no-such-server" create user_events
expect_error 1
