# treenity

Message queue system (42 project, `Docs/en.treenity.pdf`): `server` and `client` in C++23,
talking over named pipes. Two developers, Anton and Sasha; both must be able to explain every line.

## Read first

- `Docs/PLAN.md`: milestones, exit criteria, current milestone.
- `PROTOCOL.md`: the wire contract between server and client. Never change it on your own initiative:
  propose a change in its own `docs/` PR that both developers agree on.
- `Docs/adr/`: why the design is the way it is. Add a record for any new choice we would have to defend.
- `COMMITS.md`: commit and branch rules. A broken rule means grade 0.

## Commands

- `make` builds `./server` and `./client` (Debug, ASan + UBSan); `make test` runs the gtest unit tests.
- `make gitinette` checks commit messages and branch names.
- No GCC 16 on this Linux machine: `make toolchain` once.

## Rules

- Never commit to `main`. One issue → one `<type>/<name>` branch → one PR, merged with a merge commit.
  Bring `main` in with `git rebase`, never `git merge`.
- Commits: Conventional Commits, one logical change each, message honest to the diff.
- Every behaviour change comes with its check: a unit test in `tests/`, or from M1 on an e2e scenario in `tests/e2e/`.
- Program output that the subject specifies goes to stdout and nothing else does; logs and errors go to stderr.
- Keep changes small enough that the reviewer can understand all of them. Prefer explaining over generating:
  the human author must be able to rewrite the code without help.
- Code style follows the existing modules: `.cppm` modules, `import std;`, `std::expected` for errors,
  `[[nodiscard]]` on results, comments that say why.
