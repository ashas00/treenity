# Input that is not a whole record stops the producer with exit 1 and a message that names the record
# (subject VIII.2; PROTOCOL.md section 4, "Produce").
. "$(dirname "$0")/../lib.sh"

start_server
run_client "$IPC" create user_events
expect_exit 0

# Exit 1, and stderr names $1.
expect_broken() {
    expect_error 1
    grep -q "$1" "$ERR_FILE" || fail "$CMD: stderr does not name '$1': $(cat "$ERR_FILE")"
}

CLIENT_STDIN="$E2E_TMP/records"
value=$(printf '%01023d' 0)   # with a key of one byte: 1024 together

printf 'a:1\nno colon\n' >"$CLIENT_STDIN"
run_client "$IPC" produce user_events
expect_broken "line 2"

printf 'k:%s\n' "$value" >"$CLIENT_STDIN"
run_client "$IPC" produce user_events
expect_exit 0

printf 'k:%s\nkk:%s\n' "$value" "$value" >"$CLIENT_STDIN"
run_client "$IPC" produce user_events
expect_broken "line 2"

# The second record ends inside its value.
printf '\001\0\0\0a\001\0\0\0001\003\0\0\0key\005\0\0\0val' >"$CLIENT_STDIN"
run_client "$IPC" produce user_events --raw
expect_broken "record 2"

# A value of 1025 bytes.
printf '\0\0\0\0\001\004\0\0' >"$CLIENT_STDIN"
run_client "$IPC" produce user_events --raw
expect_broken "record 1"

stop_server INT
