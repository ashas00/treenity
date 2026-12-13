# 20 clients at once all get an answer, and no request is lost or mixed with another.
. "$(dirname "$0")/../lib.sh"

start_server

pids=""
for i in 01 02 03 04 05 06 07 08 09 10 11 12 13 14 15 16 17 18 19 20; do
    background "$CLIENT_BIN" "$IPC" create "topic_$i" >"$E2E_TMP/out.$i" 2>"$E2E_TMP/err.$i" </dev/null
    pids="$pids $BG_PID"
done
i=0
for pid in $pids; do
    i=$((i + 1))
    code=0
    wait_with_limit "$pid" "$CLIENT_TIME_LIMIT" || code=$?
    [ "$code" -eq 0 ] || fail "parallel client $i: exit code $code, expected 0: $(cat "$E2E_TMP"/err.* 2>/dev/null | head -n 3)"
done

run_client "$IPC" list
expect_exit 0
listed=$(tr ',' '\n' <"$OUT_FILE" | sort | tr '\n' ' ')
expected=$(for i in 01 02 03 04 05 06 07 08 09 10 11 12 13 14 15 16 17 18 19 20; do echo "topic_$i"; done | tr '\n' ' ')
[ "$listed" = "$expected" ] || fail "list after 20 parallel creates: got '$listed', expected '$expected'"

stop_server INT
