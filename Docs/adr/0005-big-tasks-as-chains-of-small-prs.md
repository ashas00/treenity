# 0005: Big tasks as chains of small PRs

- Status: proposed
- Date: 2026-12-15
- Deciders: Anton, Sasha

## Context

From M3 on, a feature touches several modules at once. A `PRODUCE` needs a topic thread, the
handlers and the client side, and one branch that holds all of it would grow far past the
roughly 400 lines of `Docs/PLAN.md` rule 5.

Our rules limit how such work can be shared:

- `main` is protected: every change is a PR, merged with a merge commit.
- We bring `main` into a branch with `git rebase`, never `git merge` (`CLAUDE.md`).
  Rebasing rewrites the branch's commits.
- Each PR is reviewed by the other person, and at the defense either of us must be able to
  explain any line (`Docs/PLAN.md` rule 3).

`Docs/PLAN.md` already says to split big work into issues and to link them with "blocked by".
It does not say what to merge first, how to merge a part that is useless on its own, or what to
do when the next part needs a PR that is still in review.

## Options

1. **One long-lived feature branch that both of us push to, merged once at the end.**
   Easy to start. But a rebase by one person rewrites the commits the other has, so every
   rebase needs a force push and the other has to recover their copy. And the final PR is too
   big to review.
2. **A chain of small PRs, each merged into `main` on its own.** Every PR stays reviewable, and
   `main` gets the work early. It needs a little planning: an order, and a way to merge parts
   that do not work yet.
3. **One branch per person, merged into each other when needed.** This needs `git merge`
   between branches, which our rules forbid, and it hides the history the reviewer has to follow.

## Decision

Option 2. A task too big for one PR is worked on as follows:

- **An issue for each part.** The parts are listed in a parent issue, or in the milestone when
  the task is a milestone. They are linked with "blocked by", and each part names its check
  (`Docs/PLAN.md` rule 2), as when #47 was split into the produce and subscribe handlers.
- **The interface first.** What the parts share is merged first, in its own small PR: a
  `PROTOCOL.md` change, an ADR, or a `.cppm` interface whose functions are stubs. After that we
  work on separate branches against it, in parallel.
- **Unfinished parts are stubs, never broken code.** A part that is not done yet fails in a way
  that says so, as `client` does with exit code 70 today. `main` builds, `make test` and `make e2e`
  pass, and `make demo` shows what is still TODO.
- **Stacked branches when a part needs an unmerged one.** Branch B is made from branch A, and B's
  PR targets A, so the reviewer sees only B's changes. When A is merged, B is rebased on `main`
  (git skips A's commits, which `main` now has), pushed with `--force-with-lease`, and its PR is
  retargeted to `main`. At most two branches on top of `main`; for more, wait for merges.
- **Each branch has one owner.** Only the owner pushes to it and rebases it. The other person
  helps with review comments, or with their own branch made from it.

## Consequences

- Every PR stays small enough for the other person to review and to explain at the defense.
- `main` always builds and passes its tests, even halfway through a feature.
- Planning comes first: before coding a big task we agree on its parts and on the interface PR.
  A wrong interface costs a follow-up PR, not a rewrite of a big branch.
- Stubs must be removed: each one is the check of the issue that replaces it, so `make demo`
  turning a TODO into a ✓ shows the part is done.
- A stacked branch costs one rebase and a force push when its base is merged.
- `COMMITS.md` gets a short "Big tasks" section that points to this record.
