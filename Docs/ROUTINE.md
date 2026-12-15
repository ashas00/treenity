# What to work on next

How each of us picks the next task between two weekly syncs (`Docs/ROLES.md`), without waiting
for the other or for an AI to decide.

## Where the answers are

| Question | Where to look |
|---|---|
| What are we building now? | `Docs/PLAN.md`: the current milestone and its exit criteria |
| What is left in it? | The open issues of that GitHub milestone |
| What can I start? | Issues without the `blocked` label whose "blocked by" issues are all closed |
| What really works? | `make demo` (✓ / TODO / ✗) and `make e2e` |
| What is waiting for me? | PRs that ask for my review; my own PRs with comments or red CI |

```sh
gh pr list --search "review-requested:@me"     # the other person waits on me
gh pr list --author @me                        # my PRs: comments, CI
gh issue list --assignee @me                   # my work in progress
gh issue list --milestone "M1 Walking skeleton" --state open
```

The milestone name must match GitHub's exactly: `M0 Protocol layer` … `M6 Defense readiness`.
The GitHub Pull Requests extension for VS Code can show the same lists as saved queries.

## What comes first

1. **Reviews of the other person's PRs.** A waiting review blocks them, and reviewing is how we
   learn the code we must explain at the defense.
2. **My own open PRs**: answer comments, fix red CI. Nearly merged work is worth more than new work.
3. **Issues of the current milestone only.** We plan one milestone ahead (`Docs/PLAN.md`, rule 1).
4. **Within it, what unblocks others**: an issue that others are "blocked by", or the shared
   interface of a big task (ADR 0005), before a leaf task.
5. **Exit criteria with no issue.** If a criterion of the milestone has no open issue, an issue is
   missing: write it, with its check (`Docs/PLAN.md`, rule 2).

When unsure, run `make demo`: the first TODO or ✗ in the subject's example is a good candidate.

## A working session

- **Start (5 minutes):** `git switch main && git pull`; check the review queue and my PRs; pick
  one issue and assign it to myself on GitHub, so the other person sees it is taken.
- **During:** one issue → `./create-branch.sh <type>/<name>` → small commits → PR (`COMMITS.md`).
- **End:** push, even if it is not finished, and comment on the issue where I stopped.
- **After a merge:** `git switch main && git pull`, `git branch -d <branch>`, `git fetch --prune`.
- **When a milestone is nearly done:** write the next milestone's issues together. This is the
  planning moment; the rest of the time we pick from the list.
