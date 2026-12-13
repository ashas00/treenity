# 0002: Lock file around writes to the main FIFO

- Status: accepted
- Date: 2026-12 (recorded 2026-12-13)
- Deciders: Anton, Sasha

## Context

Many clients write requests into the same main FIFO. POSIX keeps a single `write()` from interleaving
with other writes only up to `PIPE_BUF` bytes: 4096 on Linux, but 512 on macOS. Our frames can be up to 4096 bytes.

## Options

1. **Rely on `PIPE_BUF`**: no extra code, but on macOS frames above 512 bytes could interleave.
2. **Cap frames at 512 bytes**: too small for a 1024-byte message.
3. **`flock()` on a lock file `<ipc>@lock`** while writing a frame.

## Decision

Option 3. A client takes an exclusive `flock()`, writes the whole frame (repeating after a partial write),
and releases the lock before waiting for its reply. Implemented in `src/common/request_lock.cppm`.

## Consequences

- One extra file that the server creates and removes.
- A client that dies while holding the lock releases it automatically (the kernel drops `flock` locks on close).
- The server, as the only writer of reply and consumer FIFOs, needs no lock.
