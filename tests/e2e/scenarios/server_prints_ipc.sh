# The server prints its IPC path as the only line on stdout, and creates the main FIFO and the lock file.
. "$(dirname "$0")/../lib.sh"

start_server
sleep 0.3
[ "$(wc -l <"$SERVER_OUT")" -eq 1 ] || { show_bytes "$SERVER_OUT" >&2; fail "server stdout has more than the IPC path"; }
[ -f "$IPC@lock" ] || fail "no lock file at $IPC@lock"

stop_server INT
