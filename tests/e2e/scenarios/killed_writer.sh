# A client that dies halfway through writing a request does not stop the server from answering
# the next client (ADR 0004; issue #69). The server side is done; it waits for the client (#44, #49).
. "$(dirname "$0")/../lib.sh"

start_server

# The start of a CREATE frame: len = 16, type = 0x01, then the writer is gone.
# Opening a FIFO for writing blocks until someone reads it, so the write gets a time limit too.
(printf '\020\000\000\000\001' >"$IPC") &
wait_with_limit $! 2 || fail "could not write to $IPC within 2s: is the server reading it?"
sleep 0.5

run_client "$IPC" create user_events
expect_exit 0
expect_stdout "topic created"

stop_server INT
