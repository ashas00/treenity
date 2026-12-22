# A server that hangs stops reading, so its main FIFO fills up. A client then gives up after 2 s
# with exit 3, also one that waits for the lock another client holds (PROTOCOL.md section 4).
. "$(dirname "$0")/../lib.sh"

start_server
kill -STOP "$SERVER_PID"

# Fills the FIFO: cat blocks once it is full, and is stopped then. The bytes stay, as the server
# has the FIFO open.
background sh -c 'exec cat /dev/zero >"$1"' sh "$IPC"
sleep 0.5
kill -KILL "$BG_PID"
wait "$BG_PID" 2>/dev/null

background "$CLIENT_BIN" "$IPC" list >/dev/null 2>&1 </dev/null
first_client=$BG_PID
E2E_SERVERS="$E2E_SERVERS $first_client"   # so the cleanup stops it if a check fails
run_client "$IPC" create user_events
expect_error 3
CODE=0
wait_with_limit "$first_client" "$CLIENT_TIME_LIMIT" || CODE=$?
[ "$CODE" -eq 3 ] || fail "the first client: exit code $CODE, expected 3"
expect_no_ipc_files "$IPC@reply."
