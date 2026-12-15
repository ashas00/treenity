# AI usage log

The README must describe how AI was used, "specifying for which tasks and which parts of the project"
(subject, chapter IX). Add a line when a PR with notable AI help merges; the README section is written from this.

| Date | PR / area | Tool | What AI did | What we did |
|---|---|---|---|---|
| 2026-12 | M0: protocol modules, build, CI | _fill in_ | _fill in_ | _fill in_ |
| 2026-12-13 | `Docs/` plan and process | Claude Code | drafted the plan, roles and decision records | agreed the milestones and the role split |
| 2026-12-15 | #45 prefix index (`prefix_index`, its tests, ADR 0007) | Claude Code | proposed the trie and its API, wrote the module, the tests and the ADR | agreed the design before coding |
| 2026-12-15 | #42 client hashmap (`hash_map`, its tests, ADR 0008) | Claude Code | proposed separate chaining and the API, wrote the module, the tests and the ADR | agreed the design before coding |
| 2026-12-15 | #97 request handlers (`request_handlers`, its tests) | Claude Code | proposed the split of #47 and the handler API, wrote the module and the tests | agreed the design and the split before coding |
| 2026-12-15 | #47 server loop (`server`, `main.cpp`, its tests) | Claude Code | proposed the startup and loop design, wrote the module, `main`, the tests and the e2e list changes | agreed the design and the split before coding |
| 2026-12-15 | #48 server shutdown (`stop_signal`, the stop in `main`, tests) | Claude Code | proposed the flag with a 100 ms check against a self-pipe, wrote the module, the loop change and the tests | chose the flag over the self-pipe before coding |
| 2026-12-15 | #101 ADR 0006 server threading model | Claude Code | proposed the owner-per-state model and wrote the record | asked for it; to agree with Anton before #46 |
| 2026-12-15 | #41 protocol exit codes (`PROTOCOL.md` §3, §4, §6) | Claude Code | drafted the exit code table and the answers to the open questions from the existing modules | asked for decisions based on the code; to agree with Sasha in review |
| 2026-12-15 | #69 broken-frame recovery (`try_acquire`, `discard_waiting`, the server drain, tests) | Claude Code | wrote the drain from ADR 0004, its two helpers and the tests, proposed the 2 s cap | asked for it; checked the design against the ADR |
