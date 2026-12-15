# AI usage log

The README must describe how AI was used, "specifying for which tasks and which parts of the project"
(subject, chapter IX). Add a line when a PR with notable AI help merges; the README section is written from this.

| Date | PR / area | Tool | What AI did | What we did |
|---|---|---|---|---|
| 2026-12 | M0: protocol modules, build, CI | _fill in_ | _fill in_ | _fill in_ |
| 2026-12-13 | `Docs/` plan and process | Claude Code | drafted the plan, roles and decision records | agreed the milestones and the role split |
| 2026-12-15 | #41 protocol exit codes (`PROTOCOL.md` §3, §4, §6) | Claude Code | drafted the exit code table and the answers to the open questions from the existing modules | asked for decisions based on the code; to agree with Sasha in review |
| 2026-12-15 | #69 broken-frame recovery (`try_acquire`, `discard_waiting`, the server drain, tests) | Claude Code | wrote the drain from ADR 0004, its two helpers and the tests, proposed the 2 s cap | asked for it; checked the design against the ADR |
