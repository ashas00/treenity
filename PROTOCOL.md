# treenity wire protocol

> **Status: agreed.** Every open question is decided (section 6). A change goes through its own `docs/` PR, as below.

This document is the contract between `server` and `client`. Both sides are written by different people
in parallel, so any change to it goes through its own branch and is agreed by both before code changes.

## 1. Channels

All channels are named pipes (FIFOs). `<ipc>` is the path the server prints on start,
e.g. `/tmp/treenity.server.1337`.

| Channel | Path | Created / removed by | Direction |
|---|---|---|---|
| Main | `<ipc>` | server | clients → server |
| Reply | `<ipc>@reply.<client_pid>` | client | server → one client |
| Consumer | `<ipc>.<subscriber_name>` | server | server → one consumer |

- The server opens the main FIFO `O_RDWR`, so it never sees EOF when the last client closes it.
- The reply path uses `@`, which is not allowed in names (`^[a-zA-Z0-9_.-]{1,32}$`),
  so it can never collide with a consumer channel.
- The consumer path is the `ipc` field shown by `info`.
- The lock file `<ipc>@lock` is a regular file, not a FIFO. The server creates it next to the main FIFO
  and removes it on exit; clients lock it while writing a request (section 2).
  `@` keeps it from colliding with a consumer named `lock`.

## 2. Frames

Every message on every channel is one frame:

```
[u32 len][u8 type][payload]
```

- `len` = number of bytes after the `len` field (`type` + `payload`).
- All integers are little-endian.
- A whole frame is at most 4096 bytes.
- POSIX makes a FIFO write atomic only up to `PIPE_BUF` bytes: 4096 on Linux, but 512 on macOS.
  So a client takes an exclusive `flock()` on `<ipc>@lock`, writes the whole request frame
  (repeating `write()` after a partial one), and releases the lock before waiting for the reply.
  Frames from many clients never interleave on the main FIFO on either system.
- The server is the only writer of reply and consumer FIFOs, so they need no lock.
- A broken frame on the main FIFO (ADR 0004): once the first byte of a frame has arrived, the rest
  must arrive within 100 ms, and `len` must be in range. Otherwise the server sends no reply, discards
  what is waiting in the main FIFO until it holds the lock on `<ipc>@lock`, and goes on with the next frame.

Field types used below:

| Type | Encoding |
|---|---|
| `u8`, `u32` | fixed-size unsigned integer |
| `str` | `[u16 len][bytes]`, UTF-8, no terminating zero |
| `bytes` | `[u16 len][bytes]`, arbitrary binary data |

### Request header

Every frame sent to the main FIFO starts its payload with the sender's PID:

```
[u32 len][u8 type][u32 client_pid][request fields]
```

The server uses `client_pid` to find the reply FIFO (`<ipc>@reply.<client_pid>`) and to check
whether a consumer process is still alive (`kill(pid, 0)`).

## 3. Message types

### Requests: client → server (main FIFO)

| Code | Name | Fields after `client_pid` | Reply |
|---|---|---|---|
| `0x01` | `CREATE` | `str topic` | `OK` / `ERR` |
| `0x02` | `LIST` | — | `TOPICS` / `ERR` |
| `0x03` | `INFO` | `str subscriber` | `CLIENT_INFO` / `ERR` |
| `0x04` | `PRODUCE_OPEN` | `str topic` | `OK` / `ERR` |
| `0x05` | `PRODUCE` | `str topic`, `bytes key`, `bytes value` | `OK` / `ERR` |
| `0x06` | `SUBSCRIBE` | `str topic`, `str subscriber`, `str prefix`, `u8 has_offset`, `u32 offset` | `OK` / `ERR` |
| `0x07` | `READY` | `str subscriber` | `OK` / `ERR` |
| `0x08` | `COMMIT` | `str subscriber`, `u32 next_offset` | none |
| `0x09` | `DISCONNECT` | `str subscriber` | none |

- `PRODUCE`: `key` + `value` together are at most 1024 bytes; a longer message gets `ERR TOO_LARGE`.
  The client checks the size itself before sending (section 4); the server check is the backstop.
- `SUBSCRIBE`: an empty `prefix` means "all messages". `has_offset = 0` means `--offset` was not given
  and `offset` is ignored.
- `COMMIT`: `next_offset` is the offset the consumer wants next, i.e. `N + 1` after delivery `N`.

### Replies: server → client (reply FIFO)

| Code | Name | Fields |
|---|---|---|
| `0x81` | `OK` | — |
| `0x82` | `ERR` | `u8 code`, `str message` |
| `0x83` | `TOPICS` | `u16 count`, then `count` × `str topic` |
| `0x84` | `CLIENT_INFO` | `str subscriber`, `str topic`, `u32 offset`, `str prefix`, `str ipc` |

### Deliveries: server → consumer (consumer FIFO)

| Code | Name | Fields |
|---|---|---|
| `0x90` | `DELIVER` | `u32 offset`, `bytes key`, `bytes value` |
| `0x91` | `SHUTDOWN` | — |

### Error codes

| Code | Name | When | Client exit code |
|---|---|---|---|
| `1` | `TOPIC_EXISTS` | `CREATE` of an existing topic | 2 |
| `2` | `TOPIC_NOT_FOUND` | `PRODUCE_OPEN`, `PRODUCE`, `SUBSCRIBE` on a missing topic | 2 |
| `3` | `CLIENT_NOT_FOUND` | `INFO` of an unknown subscriber | 2 |
| `4` | `CLIENT_BUSY` | `SUBSCRIBE` with a name that is subscribed right now | 2 |
| `5` | `TOO_LARGE` | `PRODUCE` with key + value over 1024 bytes | 1 |
| `6` | `SHUTTING_DOWN` | any `PRODUCE*` or `SUBSCRIBE` after the server got SIGINT/SIGTERM | 3 |
| `7` | `BAD_REQUEST` | a frame the server cannot parse | 3 |

`message` is a human-readable text; the client prints it to stderr.

`TOPICS` is always one frame, in creation order. A frame holds 120 names of 32 characters
(4096 − 5 header − 2 count = 4089 bytes, 34 bytes per name), more if the names are shorter.
The server then cannot encode the reply, logs it and sends none, and the client exits 3 on the timeout.
We accept this limit (section 6).

## 4. Flows

### Request with a reply (`CREATE`, `LIST`, `INFO`, `PRODUCE_OPEN`, `PRODUCE`, `SUBSCRIBE`, `READY`)

1. The client creates its reply FIFO and opens it `O_RDONLY | O_NONBLOCK` **before** sending the request,
   so the server never blocks or fails on opening it. A file already at that path was left by a killed
   client that had the same PID, and is replaced.
2. The client writes the request to the main FIFO under the lock on `<ipc>@lock` (section 2).
   Taking the lock and writing may take 2 s together: a server that hangs stops reading, so the FIFO
   fills up and the client holding the lock cannot finish. No success in time → exit 3.
3. The server opens the reply FIFO `O_WRONLY | O_NONBLOCK`, writes one reply frame, closes it.
4. The client waits with `poll()` and a timeout of 2 s. No reply in time → exit 3.
   The server answers each request as soon as it reads it, so 2 s is far above a normal wait.
5. The client removes its reply FIFO before it exits, also when SIGINT or SIGTERM ends the wait in step 4.
   Then it exits 3: the server never confirmed the request, which may still be carried out.

### Client exit codes

Subject VIII.4: 0 success, 1 general error (invalid arguments, connection failure), 2 topic or client
error, 3 IPC communication error. Every failure, with the step where the client sees it:

| Failure | When the client sees it | Exit |
|---|---|---|
| Unknown subcommand, missing or extra argument, bad option | before contacting the server | 1 |
| Topic or subscriber name not matching `^[a-zA-Z0-9_.-]{1,32}$` | before contacting the server | 1 |
| `<ipc>` missing, or not a FIFO | opening the main FIFO | 1 |
| `<ipc>@lock` missing | taking the request lock | 1 |
| `<ipc>` is a FIFO with no server reading it (`ENXIO`) | opening the main FIFO | 1 |
| The reply FIFO cannot be created | before sending | 1 |
| Producer: a record over 1024 bytes, or `ERR TOO_LARGE` | before sending it / in the reply | 1 |
| Producer, text mode: a line without `:` | reading stdin | 1 |
| Producer `--raw`: EOF in the middle of a record, or a negative size | reading stdin | 1 |
| `ERR TOPIC_EXISTS`, `TOPIC_NOT_FOUND`, `CLIENT_NOT_FOUND`, `CLIENT_BUSY` | in the reply | 2 |
| The request cannot be sent within 2 s: the lock is taken or the main FIFO is full | sending | 3 |
| No reply within 2 s | waiting for the reply | 3 |
| SIGINT or SIGTERM before the reply came (`create`, `list`, `info`) | waiting for the reply | 3 |
| SIGINT or SIGTERM in a producer, and no reply to the message it has sent | waiting for the reply | 3 |
| EOF on the reply FIFO, or a reply or delivery that does not decode | reading the reply / consumer FIFO | 3 |
| `ERR SHUTTING_DOWN`, `ERR BAD_REQUEST`, or an `ERR` code the client does not know | in the reply | 3 |
| Writing the request fails after the main FIFO was opened (`EPIPE`) | sending | 3 |
| Consumer FIFO hits EOF without `SHUTDOWN` | reading deliveries | 3 |

- A missing server is a connection failure (1): nothing was ever exchanged. A server that stops
  answering after the client reached it is a server disconnection (3).
- Every failure writes one line to stderr; stdout only ever carries the output the subject specifies.
- **Precedence 1 > 3 > 2.** When more than one failure applies, the client exits with the first in that
  order. The client stops at its first failure, so in practice this fixes the order of the checks:
  arguments and names (1) are checked before the server is contacted, so a bad name for a missing
  topic exits 1, not 2.

### `list`

The client prints the names from `TOPICS` joined by `,` on one line, in creation order (`user_events,orders`).
With no topic it prints an empty line and exits 0: `list` always prints exactly one line.

### Produce

1. `PRODUCE_OPEN topic` → `OK`, or `ERR TOPIC_NOT_FOUND` → exit 2 before reading stdin.
2. For every record from stdin: `PRODUCE` → wait for `OK` → next record.
   Waiting for the ack keeps per-producer ordering and lets the client notice a dead server (exit 3).
   A record with `key` + `value` over 1024 bytes stops the producer with exit 1 and a message on stderr
   naming it (`line N` in text mode, `record N` in `--raw` mode). Records before it are already stored.
   It is not skipped: in `--raw` mode a broken record cannot be skipped either, and both modes act the same.
3. The server sends `OK` once the message is queued for its topic thread; the topic thread assigns the offset.
4. EOF on stdin between two records → exit 0, also when there was no record at all.

What counts as a record:

- **Text mode:** one line, split at its first `:`; the rest of the line, further `:` included, is the value.
  Key and value may each be empty (`:value`, `key:`). The last line may end without a newline.
  A line without `:`, an empty line too, is not a record: the producer stops with exit 1 and names it,
  as for a record that is too large.
- **`--raw` mode:** the sizes are signed (`int32`, subject VIII.2), so a negative one is an error: exit 1,
  naming the record. A size over the limit is refused before the bytes that follow are read.

On SIGINT or SIGTERM the producer sends nothing more. It waits for the reply to the message it has already
sent, drops a record it has only partly read, and exits 0. If that reply does not come in time, it exits 3.

### Subscribe (two phases)

```
client                                   server
  | SUBSCRIBE topic name prefix offset  ->  |  checks topic and name, mkfifo <ipc>.<name>
  |                                   <- OK |
  | opens <ipc>.<name> O_RDONLY             |
  | READY name                          ->  |  opens <ipc>.<name> O_WRONLY, hands the consumer
  |                                   <- OK |  to the topic thread
  | prints "subscribed to <topic>"          |
  |                              <- DELIVER |  for every matching message from the start offset
  | COMMIT name N+1                     ->  |
```

Start offset:

| Situation | Start offset |
|---|---|
| `--offset X` given | `X` |
| new subscriber | `0` |
| returning subscriber, same topic | stored committed offset |
| returning subscriber, other topic | `0` |

### Disconnect and shutdown

- **Consumer gets SIGINT/SIGTERM:** sends `DISCONNECT name` and exits with 0.
  The server closes and removes `<ipc>.<name>` but keeps the subscriber's metadata for `info` and resubscribe.
- **Server gets SIGINT/SIGTERM:**
  1. Replies `ERR SHUTTING_DOWN` to new `PRODUCE*` and `SUBSCRIBE`; still accepts `COMMIT` and `DISCONNECT`.
  2. Sends `SHUTDOWN` to every consumer.
  3. Waits up to 5 s for every consumer's `DISCONNECT`.
  4. Removes the main FIFO, the lock file and all consumer FIFOs, exits with 0.
- **Consumer gets `SHUTDOWN`:** sends `DISCONNECT name`, exits with 0.
- **Consumer FIFO hits EOF without `SHUTDOWN`:** the server died → exit 3.
- **Server cannot write to a consumer (`EPIPE`):** the consumer is dead; the server drops it like a `DISCONNECT`.

## 5. Changes from the approved plan

- Reply FIFO path is `<ipc>@reply.<client_pid>` instead of `<ipc>.reply.<client_pid>`:
  with `.` a subscriber named `reply.1234` would get the same path as the reply FIFO of process 1234.
  It also keeps "remove `<ipc>.*` on shutdown" from deleting the clients' reply FIFOs.
- Requests are written under an `flock()` on `<ipc>@lock` instead of relying on atomic writes of up to
  `PIPE_BUF` bytes: `PIPE_BUF` is 512 on macOS, and the project must run on both macOS and Linux.

## 6. Decided questions

Decided in #41, from what the code already does where it does something, unless another issue is named.

- [x] Reply timeout: **2 s stays** (`kReplyTimeout`). The server answers each request right after reading
  it, one at a time; 20 parallel requests take milliseconds. The `parallel_clients` e2e scenario checks it
  once the client exists (#44, #49).
- [x] `LIST` with many topics: **one frame**. The codec and the server's `send_reply` encode a reply into
  one frame or not at all; the subject's examples use a few topics, and splitting would add a
  multi-frame reply for a case no test needs (section 3).
- [x] `TOO_LARGE` → **exit 1**, invalid input, as `exit_code_for` already maps it. The topic exists;
  the message is what is wrong, like a broken `--raw` record (subject VIII.2: exit 1).
- [x] A text-mode producer **stops** at a too-large line with exit 1, like `--raw` mode at a broken record (section 4).
- [x] A text-mode line without `:` **stops** the producer with exit 1 (#125, section 4). Skipping it would
  lose input without the exit code showing it.
- [x] A producer stopped by a signal exits **0** once its last message is confirmed: subject VI.8 asks for a
  graceful shutdown (#125, section 4).
- [x] `list` with no topic prints **an empty line** (section 4).
- [x] Exit code for every client failure and the 1 > 3 > 2 precedence (section 4).
