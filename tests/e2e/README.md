# End-to-end tests

The evaluator's test programs run `./server` and `./client` and compare stdout and exit codes
exactly (subject, chapter VIII). Unit tests cannot see that, so these scenarios run the real binaries:
each one starts its own server, runs clients, checks their output and exit codes, stops the server
with a signal, and checks that no IPC file is left in `/tmp`.

```sh
make e2e                                  # build, then run every scenario
tests/e2e/run.sh create_topic list_topics # run some scenarios against the built binaries
```

Results: `PASS`, `FAIL` (with the failed check), `XFAIL` (fails, but listed in `expected_failures`)
and `XPASS` (listed, but passes now). The run fails on `FAIL` and `XPASS`.

## Writing a scenario

One file per behaviour in `scenarios/`, named after it. It sources `lib.sh` and stops at the first failed check:

```sh
# `create` confirms a new topic and refuses an existing one with exit 2 (subject VIII.1, VIII.4).
. "$(dirname "$0")/../lib.sh"

start_server                          # sets IPC and SERVER_PID
run_client "$IPC" create user_events  # sets CODE, OUT_FILE, ERR_FILE
expect_exit 0
expect_stdout "topic created"
run_client "$IPC" create user_events
expect_error 2                        # exit 2, stderr not empty, stdout empty
stop_server INT                       # sets SERVER_CODE
```

Helpers in `lib.sh`: `start_server`, `stop_server <signal> [pid]`, `run_client <args...>` (stdin from
`CLIENT_STDIN`), `expect_exit`, `expect_stdout <line...>`, `expect_no_stdout`, `expect_stderr`,
`expect_error <code>`, `expect_no_ipc_files <path-prefix>`, `background <command...>`, `fail <message>`.
Servers left running and their FIFOs are removed when the scenario exits, failed or not. A scenario
also fails if a sanitizer reported an error on a server's stderr.

Scenarios must run on macOS too: bash 3.2, and no `timeout`, `/proc` or GNU-only options.

## Expected failures

A scenario for behaviour that is not merged yet goes into `expected_failures` with the issue that
will make it pass. That issue's PR removes the line; until it does, `run.sh` reports `XPASS` and fails.

## Stubs and `make demo`

Until a command is implemented, it is a stub in `./client` (#79; `./server` was one until #47): it
says on stderr what is missing and which issues will add it, and exits 70. Exit 70 is not one of the
subject's codes 0–3, so no scenario can pass against a stub. `unimplemented_commands` checks every stub.

```sh
make demo   # walks the subject's example (VIII.3): ✓ done, TODO not implemented yet, ✗ broken
```

A PR that implements a command or a server step, in the same change:
- removes its `not_implemented` call from `src/client/main.cpp`,
- removes its check from `scenarios/unimplemented_commands.sh` (deleted with the last stub),
- removes the scenarios it makes pass from `expected_failures`.

`make demo` never fails: it is for seeing progress. `make e2e` is what checks the output exactly.

## Time limits

| Variable | Default | What |
|---|---|---|
| `CLIENT_TIME_LIMIT` | 6 s | a client still running after this is killed (the reply timeout is 2 s) |
| `SERVER_TIME_LIMIT` | 6 s | to print the IPC path, and to exit after a signal (the subject allows 5 s) |
| `SCENARIO_TIME_LIMIT` | 60 s | a whole scenario |

`SERVER_BIN` and `CLIENT_BIN` point the scenarios at other binaries than `./server` and `./client`.
