# Risks

What could make the project fail, how we would notice early, and what we do about it.
We go through this list at the weekly sync (`Docs/ROLES.md`): update the state of each risk,
add new ones, and move the ones that no longer apply to the end.

Last reviewed: 2026-12-15, at the start of M1 (M0: 14 of 16 issues closed; M1: 4 of 11).

| # | Risk | State |
|---|---|---|
| 1 | Process grows, product does not | watch |
| 2 | Agreements never confirmed | open |
| 3 | Concurrency gets out of control | not yet |
| 4 | One of us cannot explain the other's code | open |
| 5 | AI use not documented | open |
| 6 | The build fails on the evaluation machine | open |

## 1. Process grows, product does not

All of `src/common/` exists and is tested, but the server and the client are still stubs
(`src/server/main.cpp` 24 lines, `src/client/main.cpp` 51). Our rules, docs and tooling are now
complete enough; from here they should only change when the code needs them to.

- **Signal:** a week with no `feat/` PR merged. `make demo` shows the same TODOs as a week before.
- **What we do:** a `docs/`, `build/` or `ci/` PR needs a reason in the current milestone's work.

## 2. Agreements never confirmed

`Docs/PLAN.md` and `Docs/ROLES.md` still say "proposal", `PROTOCOL.md` says "draft" with four open
questions (§6), ADR 0005 is "proposed", the owners in `Docs/ROLES.md` are _tbd_, and no issue has an
assignee. Without an agreed split, we either both do the same work or both leave a gap.

- **Signal:** any of the above still true at the next sync.
- **What we do:** one sync to answer `PROTOCOL.md` §6 and close #41, fill in the owners, mark the
  agreed documents agreed or accepted, and assign each open M1 issue.

## 3. Concurrency gets out of control

M3–M5 bring topic threads, consumers and shutdown with a 5 s wait: shared state, locks and
signals. This is where a project becomes code nobody fully understands, and where bugs appear only
under load.

- **Signal:** a lock or shared object whose owner nobody can name; a test that fails one run in ten.
- **What we do:** ADR 0006, the server threading model (which thread owns which state, which lock
  guards it), is agreed before any M3 code (`Docs/PLAN.md`, M1). The thread sanitizer job comes with M3.

## 4. One of us cannot explain the other's code

At the defense either of us can be asked about any line (subject, chapters IV and XI).
`src/common/` was written mostly by one of us.

- **Signal:** a review that only approves; a module one of us has never walked through.
- **What we do:** the weekly walkthrough in `Docs/ROLES.md` starts now, with `src/common/`, while it
  is small. Tick the defense checklist there as modules are covered, not in M6.

## 5. AI use not documented

The README must say how AI was used (subject, chapter IV). `Docs/AI_USAGE.md` has a few lines,
while AI helped with issues, ADRs, docs and code reviews.

- **Signal:** a merged PR with AI help and no line in `Docs/AI_USAGE.md`.
- **What we do:** the PR's author adds the line before merging. We do not rebuild the history at the end.

## 6. The build fails on the evaluation machine

We rely on GCC 16 and on CMake's experimental `import std`. The evaluator builds from a fresh
clone, probably on a campus machine, where `make toolchain` downloads the compiler first.

- **Signal:** nobody has built a fresh clone on campus since the toolchain last changed.
- **What we do:** once per milestone, on a campus machine: fresh clone, `make toolchain && make &&
  make test`, timed, and the result noted here. Not first on evaluation day.
