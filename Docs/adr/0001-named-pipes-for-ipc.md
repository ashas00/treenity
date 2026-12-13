# 0001: Named pipes (FIFOs) for IPC

- Status: accepted
- Date: 2026-12 (recorded 2026-12-13)
- Deciders: Anton, Sasha

## Context

The subject allows System V message queues, POSIX message queues, or named pipes (chapter VII),
and we must justify the choice at the evaluation. The project must build and run on macOS and Linux.

## Options

1. **POSIX message queues**: message boundaries and priorities built in, but macOS does not implement
   `mq_open`, so we would lose one of our two development systems.
2. **System V message queues**: message boundaries built in and available on both, but queues are
   identified by numeric keys, outlive the process if not removed, and have small default size limits
   on macOS (`kern.sysv.msgmnb`).
3. **Named pipes**: available everywhere, visible as files (easy to debug and to clean up), and work with
   `poll()`. But they are byte streams with no message boundaries, writes are atomic only up to `PIPE_BUF`,
   and they are one-way.

## Decision

Named pipes. We add what they lack in our own layer: frames with a length header (`frame_codec`),
a reply FIFO per client for the way back, and a lock for large writes (ADR 0002).

## Consequences

- Every channel and its path rule are defined in `PROTOCOL.md` section 1.
- The server must remove every FIFO it created on exit; e2e scenarios check that `/tmp` is clean.
- A reader blocked on a FIFO is not woken by `close()` on the other side while it is open
  elsewhere, so shutdown uses an explicit `SHUTDOWN` frame (`PROTOCOL.md` section 4).
