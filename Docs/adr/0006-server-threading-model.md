# 0006: Server threading model

- Status: proposed
- Date: 2026-12-15
- Deciders: Anton, Sasha

## Context

The subject asks for at least one dedicated thread per topic and for safe access when several
threads touch the same topic data (VI.7, X.2), and the README must explain the threading model and
the synchronization strategy (chapter IX). M1 has one thread: the request loop in
`src/server/main.cpp` reads the main FIFO and answers every request. M3 adds topic threads
(#46), M4 consumers (#72), M5 the shutdown with consumers (#74). This record fixes who owns what
before that code is written, so it is added without rewriting the loop.

The state of a running server:

- the topic registry (names in creation order), and each topic's message log (`TopicLog`);
- the client index: name → topic, committed offset, prefix, IPC path (`HashMap`, VI.5);
- per topic, the consumers attached right now: their open FIFO, their prefix (`PrefixIndex`) and
  the next offset to deliver to each.

The order rules (VIII.5): one producer's messages are stored in the order sent, and each consumer
receives in offset order, with no message twice.

## Options

1. **Shared state under one global mutex.** Every thread locks it for every access. Easy to start,
   but a topic thread writing to a slow consumer would hold up every request of every topic, and
   each new access is one more place to get the locking wrong.
2. **Shared state with fine-grained locks** (`std::shared_mutex` per topic log, a mutex per consumer
   list, as X.2 hints). Threads run in parallel, but a delivery then needs two or three locks, in
   a fixed order, and "no message twice" when a consumer attaches while messages arrive is a race
   to reason about.
3. **One owner per piece of state, and queues between owners.** Each piece of state is touched by
   one thread only. The main thread sends work to a topic thread through that topic's queue, the
   only thing both lock.

## Decision

Option 3.

**The main thread** (the request loop) owns the topic registry and the client index. It handles
every request, so `CREATE`, `LIST`, `INFO`, `COMMIT`, `DISCONNECT` and the checks of `PRODUCE` and
`SUBSCRIBE` need no lock. It never touches a topic's log or consumers directly. It also keeps, in
the client index, which names are attached right now and to which topic, from `READY`,
`DISCONNECT` and the drops the topic threads report. It creates and removes the consumer FIFO
files (`<ipc>.<name>`), and opens a consumer's FIFO at `READY` (PROTOCOL.md section 4,
"Subscribe"), so it can answer `ERR` if that fails; the topic thread only writes to it and
closes it.

**Each topic thread** owns its topic's log, its `PrefixIndex` and its attached consumers with
their FIFOs and next offsets. It is the only thread that assigns offsets, writes to consumer FIFOs
or reads the log.

**Each topic has a command queue**: a `std::deque`, a `std::mutex` and a
`std::condition_variable`. The main thread pushes, the topic thread waits on the condition
variable and pops. The commands are:

- *append* (key, value): the thread appends to the log, which assigns the next offset, then
  sends `DELIVER` to every attached consumer whose prefix matches. The main thread answers
  `PRODUCE` with `OK` once the command is queued (PROTOCOL.md section 4).
- *attach* (name, opened FIFO, prefix, start offset), at `READY`: the thread first sends every
  matching message from the start offset to the end of the log, then adds the consumer for the
  live messages. Since the same thread appends and catches up, no message arrives in between:
  each one is sent once, in offset order. A consumer already attached under the same name is
  dropped first (see "Re-subscribing a name" below).
- *detach* (name), at `DISCONNECT`: the thread closes the FIFO and forgets the consumer. The main
  thread removes the FIFO file.
- *stop*, at shutdown (M5): the thread sends `SHUTDOWN` to its consumers, closes their FIFOs and
  returns (see "Shutdown" below).

**Each topic thread also has a drop queue back to the main thread**: a `std::deque` of names and
a `std::mutex`. The topic thread pushes the name of every consumer it drops (a failed or late
write, below); the main thread empties it once per turn of its loop, which runs at least every
`kStopCheckInterval` (100 ms), and marks those names as no longer attached.

**Writes to a consumer FIFO have a deadline.** Each consumer FIFO is opened
`O_WRONLY | O_NONBLOCK`, and `Fifo::write_frame` gets an optional deadline, as `read_frame` did for
ADR 0004: `poll()` for `POLLOUT` with the time left before every `write()`. If a consumer has not
made room within `kDeliverTimeout` (1 s), or the write fails with `EPIPE`, the thread drops it
like a `DISCONNECT` and reports the name. So a consumer that stops reading costs its topic at most
1 s per message and then is gone: it can neither stall the other consumers for good nor keep the
thread from popping *stop*. A dropped consumer may get half a frame and then EOF; it exits 3,
which is right for a consumer the server gave up on. `EPIPE` instead of a fatal signal relies on
the server ignoring SIGPIPE, which `Server::start` does (`src/server/server.cppm`).

The queue's mutex is held only to push or pop, never while a FIFO is written, and no thread ever
holds two locks, so there is no lock order to keep and no deadlock.

**Committed offsets stay with the main thread.** `COMMIT` arrives on the main FIFO, so the main
thread stores it in the client index, where `INFO` and a later `SUBSCRIBE` read it. The topic thread
keeps its own "next offset to deliver" and does not wait for commits.

**A dead consumer.** When a write fails, the topic thread drops that consumer, goes on with the
others and reports the name on its drop queue. A consumer that died while no message came is not
noticed by its topic thread, so the busy check does not rely on it: at `SUBSCRIBE` a name is busy
only while the PID that subscribed it is alive (`kill(pid, 0)`, PROTOCOL.md section 2).

**Re-subscribing a name.** When `SUBSCRIBE` passes the busy check for a name the client index still
marks as attached, its old process is dead but a topic thread may still hold it. The main thread
then sends *detach* (name) to that topic, which may be a different topic than the new one, and
removes the old FIFO file before `mkfifo`. *attach* also drops any consumer with the same name, so
a topic thread never holds two consumers under one name.

**Shutdown.** When the stop flag is set, the main thread:

1. answers `ERR SHUTTING_DOWN` to every new `PRODUCE*` and `SUBSCRIBE` from then on;
2. pushes *stop* to every topic queue; each topic thread sends `SHUTDOWN` to its consumers (with the
   same deadline), closes their FIFOs, and returns;
3. keeps serving the main FIFO, with `COMMIT` and `DISCONNECT`, and emptying the drop queues, until
   no name is attached any more or `kShutdownGrace` (5 s) has passed;
4. joins the topic threads, which have returned by then, and removes all IPC files.

The deadline on writes is what bounds step 2: no topic thread can stay blocked on a consumer.

**Where the threads live.** Each topic in the registry holds its `TopicLog`, its command queue, its
drop queue and its thread, with the thread declared last. Members are destroyed in reverse order,
so the thread is joined before the log and the queues it uses are destroyed.

**Signals.** The SIGINT/SIGTERM handler only sets the stop flag (`stop_signal`); it may run on any
thread, and only the main thread reads the flag (#48). The main thread does not depend on its own
`read()` being interrupted: it waits at most `kStopCheckInterval` at a time and checks the flag in
between, so it does not matter which thread the signal lands on.

## Consequences

- Each data structure has one thread, so `HashMap`, `PrefixIndex` and `TopicRegistry` stay
  without locks, as they are now. `TopicLog` keeps its mutex, though under this model only its
  topic thread uses it.
- The README "Architecture" section is written from this record.
- A consumer that does not read holds up the other consumers of its topic for at most
  `kDeliverTimeout` (1 s), once its FIFO is full (64 KiB on Linux, 8 KiB measured on macOS), and is
  then dropped. Other topics and requests are never held up.
- `Fifo::write_frame` gets an optional deadline, and `kDeliverTimeout` joins `protocol_constants`.
- A PID reused by another process makes a dead consumer's name look busy until that process exits.
  This is rare enough to accept.
- `PRODUCE` is answered before the message has an offset; the producer does not need it.
- To test:
  - the thread sanitizer job from M3 on (`Docs/PLAN.md`);
  - gtest: a topic thread that attaches a consumer while messages are appended delivers the offsets in
    order, once each (#46);
  - gtest: `write_frame` with a deadline fails with `std::errc::timed_out` on a full FIFO nobody reads;
  - e2e: a consumer stopped with SIGSTOP is dropped, the other consumer of its topic keeps receiving,
    and SIGINT to the server still exits within 5 s and leaves `/tmp` clean (#74);
  - e2e: `kill -9` of a consumer, then `sub` with the same name, gets the deliveries (#72).
