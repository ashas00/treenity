# treenity: implementation plan

> **Status: proposal.** Agree on it together, then change it only through a `docs/` PR like any other code.

This plan splits the subject (`Docs/en.treenity.pdf`) into milestones. Each milestone has a goal,
the issues it contains, and **exit criteria**: checks that pass or fail without any discussion.
A milestone is done when its checks are in CI and green. After that they stay in CI, so a later
milestone cannot break an earlier one without a red build.

## 1. How we keep control

The batch of generated issues worked while the work was small, independent protocol modules.
From here on the pieces depend on each other (server loop, topic threads, consumers), and three
risks grow: code nobody fully understands, issues that drift from the real design, and regressions
that only show up when the whole system runs. Five rules address them:

1. **Plan one milestone ahead, not the whole project.** Issues for milestone *N+1* are written
   when milestone *N* is nearly done, against the code that exists then. Later milestones stay
   one paragraph in this file until then.
2. **Every issue names its check.** An issue says which unit test or e2e scenario proves it is
   done (template: `.github/ISSUE_TEMPLATE/task.md`). If no check can be named, the issue is not
   ready to be worked on.
3. **Every PR is reviewed by the other person, and the reviewer must be able to explain it.**
   At the defense either of us can be asked about any part of the code (subject, chapters IV and XI).
   A review that only says "LGTM" doesn't count as a review. See `Docs/ROLES.md`.
4. **Decisions are written down where they are made.** Wire format → `PROTOCOL.md`;
   any other design choice we would have to defend → a short record in `Docs/adr/`.
5. **Small PRs.** One issue → one branch → one PR, roughly under 400 changed lines excluding tests.
   Bigger work is split into issues first.

## 2. Verification layers

| Layer | What it proves | How to run it | In CI |
|---|---|---|---|
| gitinette | commit messages, branch names, merge strategy (grade 0 if broken) | `make gitinette` | yes, every PR |
| Unit tests (gtest) | each module on its own: codec, FIFO, hashmap, trie... | `make test` | yes, ASan + UBSan |
| E2E scenarios (new in M1) | `server` + `client` as the evaluator runs them: exact stdout, exit codes, no files left in `/tmp` | `make e2e` | yes, from M1 on |
| Thread sanitizer job (new in M3) | no data races once topic threads exist | `make test e2e SANITIZERS=-fsanitize=thread` | yes, from M3 on |
| Subject testers | `ft_fish` → server → `ft_aquarium` works | manually, by checklist in M5 | no |

E2E scenarios are the most important layer to add: the subject is graded by test binaries that
compare stdout and exit codes exactly (chapter VIII), and unit tests cannot see that.
Each scenario is a small shell script in `tests/e2e/` that starts its own server, runs clients,
compares output and exit codes, sends SIGINT, and checks that no IPC file is left behind.

## 3. Milestones

Dependencies: `M1 → M3 → M4 → M5 → M6`. **M2 has no dependency on IPC and runs in parallel with M1**,
so each of us has independent work from the start.

### M0: Protocol layer

Done: protocol modules in `src/common/` (byte reader/writer, frame codec, FIFO, request lock, IPC paths,
name validation, exit codes), the build on macOS, Linux and campus, CI with gitinette and unit tests.

Issues (GitHub milestone "Protocol layer", renamed to `M0 Protocol layer`):

| Issue | What | Depends on |
|---|---|---|
| #41 `docs/protocol-exit-codes` | client exit code for every failure, the 1 > 3 > 2 precedence, **and** the open questions of `PROTOCOL.md` §6 | — |
| #11 `feat/request-messages` | request structs | — |
| #12 `feat/reply-messages` | reply structs | — |
| #13 `feat/delivery-messages` | delivery structs | — |
| #14 `feat/message-codec` | encode / decode every message | #11, #12, #13 |
| #53 `build/makefile-cxxflags` | C++ standard visible in the Makefile | — |

Decisions #41 has to record (both of us agree, before M1 code depends on them):
- What `list` prints when there is no topic: an empty line or nothing.
- The exit code of `TOO_LARGE`, and whether a text producer skips such a line or stops.
- Whether 2 s is the reply timeout, and whether `TOPICS` may need more than one frame.

M0 is closed when every issue above is merged and `PROTOCOL.md` says "Status: agreed".

### M1: Walking skeleton (`create`, `list`)

Goal: the smallest end-to-end path through every layer: client → main FIFO → server → reply FIFO → client.
M1 needs nothing from the subscriber, topic-thread or data-structure work, so it is not blocked by it.

| Issue | What | Depends on |
|---|---|---|
| `test/e2e-harness` (new) | `tests/e2e/`, `make e2e`, CI step; the exit criteria below as scenarios | — (scenarios fail until the server and client land) |
| #43 `feat/topic-log` | topic registry (`create`, `find`, `names`) and the per-topic log | — |
| #44 `feat/client-request` | one request/reply exchange on the client side | #14, #41 |
| #47 `feat/server-loop` (**narrowed**) | startup, request loop, `CREATE`, `LIST`, `BAD_REQUEST` | #14, #43 |
| #48 `feat/server-shutdown` (**narrowed**) | SIGINT/SIGTERM: remove the main FIFO and the lock file, exit 0 | #47 |
| #49 `feat/client-commands` (**narrowed**) | argument parser for every subcommand, `create`, `list` | parser: none; commands: #44 |
| `feat/broken-frame-recovery` (new) | what the server does with a partial or malformed frame on the main FIFO | #47, ADR 0004 |
| `ci/macos-build` (new) | build and run `make test` on macOS in CI | — |

What moved out of the narrowed issues:
- The other handlers of #47 → `feat/server-produce-handlers` (M3) and `feat/server-subscribe-handlers` (M4).
- `SHUTDOWN` to consumers and the 5 s wait from #48 → `feat/shutdown-consumers` (M5).
- `info` and its JSON from #49 → `feat/client-info` (M4).
- #18 `feat/subscriber-registry` is server state, not protocol → M4.

Also in M1, with no issue of its own:
- ADR 0004 for the broken-frame policy (below), before `feat/broken-frame-recovery`.
- ADR 0005 for the server threading model (which thread owns which state, and which lock guards it),
  agreed at the end of M1, so that M3 adds topic threads without rewriting the loop.
- Get `ft_fish` and `ft_aquarium` from the subject archive and note what they send and expect
  (topic names, `--raw`, prefixes), in case it changes M3 or M4.
- The italic first line of the README with both logins.

Exit criteria (e2e):
- `./server` prints one line to stdout, the IPC path, **flushed** (the test reads it through a pipe);
  the FIFO and the lock file exist.
- `create user_events` prints `topic created`, exit 0; again → exit 2, message on stderr.
- `list` prints `user_events,orders` (comma-separated, creation order, nothing else on stdout).
- An invalid topic name, an unknown subcommand or a missing argument → exit 1 without contacting the server.
- An IPC path with no server behind it (missing, or not a FIFO) → exit 1.
- A server that does not answer (stopped with SIGSTOP) → the client exits 3 within the reply timeout
  and leaves no reply FIFO.
- After SIGINT or SIGTERM the server exits 0 and none of `<ipc>`, `<ipc>@lock`, `<ipc>@reply.*` is left.
- Two servers run side by side without interfering.
- A client killed halfway through writing a request does not stop the server from answering the next client.
- 20 clients running `create` in parallel all get an answer, and `list` shows 20 topics.

M1 is closed when all of this is green in CI on Linux and macOS; then tag `main` as `m1`.

#### Open decision: broken frames on the main FIFO (ADR 0004)

Proposed in `Docs/adr/0004-broken-frames-on-the-main-fifo.md` (#82): option 1, draining under the lock.

The server opens the main FIFO for reading and writing, so it never sees EOF. Today `read_frame`
(`src/common/fifo.cppm`) therefore waits forever for the rest of a frame from a client that died while
writing it, and after a bad `len` it cannot tell where the next frame starts. Options:
1. A short deadline for the rest of a frame once its header arrived; on any broken frame, drain everything
   that is waiting in the FIFO. The clients whose requests were dropped time out and exit 3.
2. The same deadline, then recreate the main FIFO at the same path.
3. Accept the risk and document it.

### M2: Data structures (parallel with M1)

Issues: #42 `feat/client-hashmap`, #45 `feat/prefix-index`.

Goal: the two structures the subject grades separately, finished and tested before anything uses them.

- Client index: our own hashmap with explicit collision handling (the subject forbids
  `std::unordered_map` here). Record the choice of chaining or open addressing in an ADR.
- Prefix index: the structure that finds every consumer whose prefix matches a message key.
  Empty-prefix consumers go straight into the delivery list without walking it (VI.9).

Exit criteria (unit tests, subject VI.11): exact match, prefix match, no match, empty prefix,
several consumers on one prefix, empty structure, one element, a large set (e.g. 100k keys),
mixed prefixes end to end; hashmap: collisions, growth, erase, re-insert. ASan clean.

### M3: Produce

Issues: #46 `feat/topic-thread`, #50 `feat/producer`, `feat/server-produce-handlers` (new, split from #47).

Goal: messages reach the server and are stored in order.

- Topic storage and **one thread per topic** that assigns offsets (VI.7).
- `PRODUCE_OPEN` / `PRODUCE`; the client reads `key:body` lines and `--raw` records.

Exit criteria:
- e2e: producing to a missing topic exits 2 before stdin is read.
- e2e: `--raw` input that ends in the middle of a record exits 1, message on stderr.
- e2e: key + value over 1024 bytes is rejected (exit code as decided in `PROTOCOL.md`).
- unit: one producer's messages get consecutive offsets in send order.
- CI: the thread sanitizer job is added and green.

### M4: Subscribe, deliver, commit, info

Issues: #18 `feat/subscriber-registry`, #51 `feat/consumer`, `feat/server-subscribe-handlers`
(new, split from #47), `feat/client-info` (new, split from #49).

Goal: the full example from subject VIII.3 works byte for byte.

- `SUBSCRIBE` / `READY` / `DELIVER` / `COMMIT`, prefix filtering through the M2 index, start offsets
  (new subscriber, returning subscriber, `--offset`), `--raw` output.
- `info` prints the JSON with `client`, `topic`, `offset`, `prefix`, `ipc`.

Exit criteria (e2e):
- The VIII.3 transcript: consumer stdout is exactly `subscribed to user_events` and the two
  `user.create` lines; `info client0` prints `"offset":4` after the commits.
- A returning subscriber resumes from its committed offset; `--offset` overrides it.
- A second subscriber with the same name at the same time exits 2; `info` of an unknown client exits 2.
- Two consumers with different prefixes on one topic each get only their own messages.

### M5: Shutdown and robustness

Issues: `feat/shutdown-consumers` (new, split from #48).

Goal: nothing hangs and nothing is left behind.

- Server SIGINT/SIGTERM: `SHUTDOWN` to every consumer, wait up to 5 s for `DISCONNECT`, remove all IPC files.
- Consumer SIGINT: `DISCONNECT`, exit 0. Server death seen by a consumer: exit 3.
- Dead consumer (`EPIPE`): the server drops it and keeps serving the others.

Exit criteria:
- e2e: after SIGINT to the server, every subscribed consumer exits 0 within 5 s, and `/tmp` is clean.
- e2e: `kill -9` of a consumer does not stop deliveries to the other consumers.
- e2e: `kill -9` of the server makes a waiting consumer exit 3.
- Manual checklist: `ft_fish` and `ft_aquarium` (subject VIII.6) run against our server for a minute.

### M6: Defense readiness

Issues: #52 `docs/readme`.

- README with every required section (subject IX): italic first line with both logins, Description,
  Instructions, Resources with AI usage, Architecture, IPC Choice, Data Structures, Testing.
- `./gitinette --evaluation` clean on a fresh clone.
- Each of us walks the other through the modules they did not write (checklist in `Docs/ROLES.md`).
- Recode drill: each of us makes one small change requested by the other in a module they did not write,
  within 15 minutes (subject XI).

## 4. GitHub setup

- One **GitHub milestone** per section above (`M1 Walking skeleton`, ...). An issue belongs to exactly one.
- Labels: `server`, `client`, `common`, `test`, `docs`, `blocked`. Dependencies stay as GitHub
  "blocked by" links; the plan above only fixes the order between milestones.
- Issue title = branch name, as today (`feat/topic-registry`). Template: `.github/ISSUE_TEMPLATE/task.md`.
- A milestone is closed when its exit-criteria checks are merged and green on `main`, not when its issues are closed.
