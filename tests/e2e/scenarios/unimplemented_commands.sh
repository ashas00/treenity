# A command that is not implemented yet says so on stderr and exits 70 (EX_SOFTWARE), never one of
# the subject's codes 0-3, so no other scenario can pass against a stub (#79).
# A PR that implements a command or a server step removes its check here; the scenario is deleted
# together with the last stub.
. "$(dirname "$0")/../lib.sh"

# The last program ran exited 70, printed nothing on stdout, and its stderr names "TODO $1".
expect_todo() {
    expect_exit 70
    expect_no_stdout
    grep -q "TODO $1" "$ERR_FILE" || fail "$CMD: stderr does not say 'TODO $1'"
}

# The stubs do not contact a server, so none is started.
ipc="$E2E_TMP/no-server"

run_client "$ipc" create user_events
expect_todo create
run_client "$ipc" list
expect_todo list
run_client "$ipc" produce user_events
expect_todo produce
run_client "$ipc" subscribe user_events client0
expect_todo subscribe
run_client "$ipc" info client0
expect_todo info

# Not start_server: that waits for an IPC path, which the stub must never print. Runs the server
# like run_client runs a client, so the checks above apply to it too.
CMD="server"
OUT_FILE="$E2E_TMP/server.out"
ERR_FILE="$E2E_TMP/server.err"
background "$SERVER_BIN" >"$OUT_FILE" 2>"$ERR_FILE" </dev/null
CODE=0
wait_with_limit "$BG_PID" "$SERVER_TIME_LIMIT" || CODE=$?
expect_todo "create the main FIFO"
