# 0004: Broken frames on the main FIFO

- Status: accepted
- Date: 2026-12-14
- Deciders: Anton, Sasha

## Context

All clients write their requests into one main FIFO, and the server reads it as one byte stream.
Frame boundaries come only from the `len` field (`PROTOCOL.md` §2). A frame breaks in two ways:

- **Torn**: the writer dies after writing part of a frame. The server opens the FIFO `O_RDWR`, so it
  never sees EOF, and `Fifo::read_frame` waits forever for the rest. The server stops answering.
- **Bad `len`**: 0, or larger than a frame can be. The server cannot tell where the next frame starts.

A bad `type` or payload is not a broken frame: `len` is still right, the stream stays in step, and
the server answers `ERR BAD_REQUEST` as usual.

Three facts limit what any policy can do:

1. One `write()` of at most `PIPE_BUF` bytes is atomic, and our client writes a frame with one `write()`.
   `PIPE_BUF` is 4096 on Linux, the largest frame, so our client cannot tear a frame there.
   On macOS it is 512, and a `PRODUCE` frame (up to about 1070 bytes) can be torn.
2. A dead writer's `flock()` on `<ipc>@lock` is released at once (ADR 0002). The next client can
   write its frame right after the torn one, and its first bytes are then read as the rest of the torn frame.
   No deadline can prevent this: the bytes arrive in time.
3. The main FIFO is blocking, so `read()` itself blocks. The `poll()` in `Fifo::read_fully` only runs
   after `EAGAIN`, so today there is no place where a deadline could fire.

## Options

1. **Deadline for the rest of a frame, then drain.** Once the first byte of a frame has arrived, the
   rest must come within a short deadline. On a torn frame or a bad `len`, the server throws away
   everything waiting in the FIFO. Simple; clients whose requests were thrown away time out and exit 3.
2. **Deadline, then recreate the main FIFO at the same path.** Clients that already opened the old FIFO
   write into a pipe nobody reads, and for a moment the path does not exist, so a client starting
   then exits 1 with "no server". More failures than option 1, not fewer.
3. **Accept the risk and document it.** No code, but one bad client stops the server for everyone,
   which the `killed_writer` e2e scenario (#69) forbids.

## Decision

Option 1, with these details:

- **Deadline**: 100 ms, as `kFrameRestTimeout` in `protocol_constants`. A live writer holds the lock
  and writes at most 4096 bytes, so it needs far less; and it is well below the 2 s reply timeout.
  Waiting for the *first* byte of a frame stays unlimited: an idle server just waits.
- **Enforcing it**: `read_fully` calls `poll()` with the time left before every `read()`. The main FIFO
  stays blocking `O_RDWR`, so `PROTOCOL.md` §1 does not change.
- **Draining under the lock**: after a broken frame, the server reads and discards what is waiting,
  and between reads tries `flock(LOCK_EX | LOCK_NB)` on `<ipc>@lock`. Once it holds the lock, no client is
  halfway through a frame, so after one last drain the stream starts at a frame boundary. Then it
  releases the lock. It keeps draining while it tries, because a writer blocked on a full FIFO holds
  the lock until the server reads, and a blocking `flock()` would deadlock with it.
- **No reply** to a broken frame: its `client_pid` cannot be trusted.

## Consequences

- A client that dies halfway through a frame costs at most the requests waiting at that moment;
  their clients exit 3 after the reply timeout. The server keeps serving.
- Remaining risk (fact 2): if the next client writes within the same moment, its frame is merged
  with the torn one and lost, and the merged bytes may even decode as a request. Only possible
  with frames over `PIPE_BUF`, that is, on macOS with frames over 512 bytes. We accept it.
- `PROTOCOL.md` §2 gets the policy and the deadline.
- Tests (#69):
  - unit: a partial frame followed by nothing makes `read_frame` fail with `std::errc::timed_out`
    within the deadline;
  - unit: a frame with a bad `len` is reported, and a whole frame written after the drain is read;
  - e2e: `killed_writer` must keep its pause before the next client longer than the deadline, or
    it tests fact 2 instead of the policy.
