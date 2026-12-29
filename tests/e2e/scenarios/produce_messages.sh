# `produce` sends records from stdin, text or --raw, prints nothing and exits 0 (subject VIII.1, VIII.2).
. "$(dirname "$0")/../lib.sh"

start_server
run_client "$IPC" create user_events
expect_exit 0

expect_produced() {
    expect_exit 0
    expect_no_stdout
    [ ! -s "$ERR_FILE" ] || fail "$CMD: printed on stderr: $(cat "$ERR_FILE")"
}

CLIENT_STDIN="$E2E_TMP/records"
printf 'user.create:{"user":"reach","age":25}\n:no key\nno value:\nlast:without newline' >"$CLIENT_STDIN"
run_client "$IPC" produce user_events
expect_produced

# Two records: "key" -> "value", then an empty key and value.
printf '\003\0\0\0key\005\0\0\0value\0\0\0\0\0\0\0\0' >"$CLIENT_STDIN"
run_client "$IPC" produce user_events --raw
expect_produced

unset CLIENT_STDIN
run_client "$IPC" produce user_events
expect_produced
run_client "$IPC" produce user_events --raw
expect_produced

expect_no_ipc_files "$IPC@reply."
stop_server INT
[ "$SERVER_CODE" -eq 0 ] || fail "server exited with $SERVER_CODE after SIGINT, expected 0"
expect_no_ipc_files "$IPC"
