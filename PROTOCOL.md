# treenity wire protocol

> **Status: draft for review.** Shared protocol constants and message type codes are implemented; other protocol behavior is still under development. Open questions are at the end.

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

## 4. Flows

### Request with a reply (`CREATE`, `LIST`, `INFO`, `PRODUCE_OPEN`, `PRODUCE`, `SUBSCRIBE`, `READY`)

1. The client creates its reply FIFO and opens it `O_RDONLY | O_NONBLOCK` **before** sending the request,
   so the server never blocks or fails on opening it.
2. The client writes the request to the main FIFO under the lock on `<ipc>@lock` (section 2).
3. The server opens the reply FIFO `O_WRONLY | O_NONBLOCK`, writes one reply frame, closes it.
4. The client waits with `poll()` and a timeout of 2 s. No reply in time → exit 3.
5. The client removes its reply FIFO before it exits.

### Produce

1. `PRODUCE_OPEN topic` → `OK`, or `ERR TOPIC_NOT_FOUND` → exit 2 before reading stdin.
2. For every record from stdin: `PRODUCE` → wait for `OK` → next record.
   Waiting for the ack keeps per-producer ordering and lets the client notice a dead server (exit 3).
3. The server sends `OK` once the message is queued for its topic thread; the topic thread assigns the offset.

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

## 6. Open questions

- [ ] Reply timeout: is 2 s right for a loaded server?
- [ ] `LIST` with many topics: 4096 bytes fit about 120 names of 32 characters. Enough, or split the reply?
- [ ] `TOO_LARGE` → exit 1 (invalid input) or 2? The subject does not say.
- [ ] Should a text-mode producer skip a too-large line like other broken lines (`line N: ...`, exit 1 at the end)?
