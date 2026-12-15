# Roles and review

> **Status: proposal.** The split below is a starting point. Agree on it, then fill in the names.

We are two: **Anton** (`adudnik`) and **Sasha** (`ashas00`). Both of us must be able to explain every
part of the project at the defense, so ownership means "drives and answers first", never "the only one who knows".

## Owners

| Area | Owner | Reviewer | Notes |
|---|---|---|---|
| `PROTOCOL.md` | both | both | changes only by agreement, in their own `docs/` PR |
| `src/common/` transport (FIFO, lock, paths, codec) | Sasha | Anton | mostly done in M0 |
| Server: request loop, topics, topic threads, shutdown | _tbd_ | _other_ | M1, M3–M5 |
| Client: CLI, producer, consumer | _tbd_ | _other_ | M1, M3–M5 |
| Data structures: client hashmap, prefix index | _tbd_ | _other_ | M2, parallel with M1 |
| Build, CI, toolchain, e2e harness | Sasha | Anton | |
| README, `Docs/` | Anton | Sasha | |

A suggested split for the open rows: one of us takes **server + data structures** (the structures
are used only by the server), the other takes **client + e2e harness** (the e2e harness tests what
the client prints). Server and client then meet only at `PROTOCOL.md`, which already exists.

## Weekly sync (15 minutes)

1. What merged; whether every check on `main` is green.
2. Is the current milestone on track? Do issues for the next one need writing (`Docs/PLAN.md`, rule 1)?
3. Open design questions → decide now, or one of us writes an ADR draft by a set date.
4. One walkthrough: the author explains one merged module to the other for five minutes.
5. The risk list in `Docs/RISKS.md`: update each state, add new risks.

Between syncs, each of us picks the next task as in `Docs/ROUTINE.md`.

## Pull requests

- **Author:** links the issue, keeps the PR small, writes in the PR how to verify it (which test or scenario),
  runs `make test` (and `make e2e` from M1 on) before asking for review.
- **Reviewer:** checks out the branch and runs the checks, reads every line, and asks about anything they
  could not explain at the defense. Approve only when you could explain it yourself.
- Merge with **Create a merge commit**, after CI is green. Never squash (git guidelines II.2.2).

## AI use

The subject (chapter IV) allows AI, but holds us responsible for every line, and the README must say
how AI was used. So:

- Write the issue and its checks yourself; let AI help with implementation, tests and wording.
- Don't merge code you could not rewrite without the AI.
- Note notable AI use in `Docs/AI_USAGE.md` when the PR merges; the README's Resources section is built from it.

## Defense checklist (M6)

For every module in `src/`, each of us can answer without looking:
what it does, why it is built this way, what happens on error, and how it is tested.

- [ ] `src/common/*` explained by Sasha to Anton, then by Anton back to Sasha
- [ ] server modules
- [ ] client modules
- [ ] data structures (including complexity and the collision strategy)
- [ ] IPC choice: why FIFOs and not System V or POSIX queues; how replies work
