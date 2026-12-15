# Decision records

One short file per design choice we would have to defend at the evaluation, or that the other
person needs in order to understand the code. Wire-format details belong in `PROTOCOL.md` instead.

- Name: `NNNN-short-title.md`, numbered in order. Copy `0000-template.md`.
- Status: `proposed` → `accepted`, or later `superseded by NNNN`. Never rewrite an accepted record:
  write a new one that supersedes it.
- A record is merged in its own `docs/` PR, or in the PR whose code it explains.

| # | Decision | Status |
|---|---|---|
| [0001](0001-named-pipes-for-ipc.md) | Named pipes (FIFOs) for IPC | accepted |
| [0002](0002-lock-file-for-main-fifo-writes.md) | Lock file around writes to the main FIFO | accepted |
| [0003](0003-cpp23-modules-and-toolchain.md) | C++23 modules with `import std` | accepted |
| [0004](0004-broken-frames-on-the-main-fifo.md) | Broken frames on the main FIFO: deadline, then drain | accepted |
| [0005](0005-big-tasks-as-chains-of-small-prs.md) | Big tasks as chains of small PRs | proposed |
| [0006](0006-server-threading-model.md) | Server threading model: one owner per state, a queue per topic | proposed |
| [0007](0007-trie-for-the-prefix-index.md) | A trie for the prefix index | proposed |
| [0008](0008-separate-chaining-for-the-client-hashmap.md) | Separate chaining for the client hashmap | proposed |

Still to write when the code is made:
how consumers are woken up on shutdown (M5).
