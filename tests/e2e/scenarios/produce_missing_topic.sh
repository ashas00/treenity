# Producing to a topic that does not exist exits 2 before stdin is read (subject VIII.1).
. "$(dirname "$0")/../lib.sh"

start_server

# A FIFO this script keeps open and never writes to: a client that reads it first would hang.
CLIENT_STDIN="$E2E_TMP/silent"
mkfifo "$CLIENT_STDIN"
exec 9<>"$CLIENT_STDIN"
run_client "$IPC" produce user_events
expect_error 2
exec 9>&-

stop_server INT
