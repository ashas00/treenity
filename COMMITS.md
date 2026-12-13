# Commit & Branch Conventions

This project follows [Conventional Commits](https://www.conventionalcommits.org/).
`./gitinette --evaluation` checks every commit and branch against these rules.

## Commit message format

```
<type>(<scope>): <summary>
```

- **type**: what kind of change (see table below), lowercase
- **scope**: optional, the area touched (`build`, `parser`, `tree`, ...)
- **summary**: imperative mood, lowercase start, no trailing period, under ~72 chars

| type       | use for                                         |
|------------|-------------------------------------------------|
| `feat`     | a new feature                                   |
| `fix`      | a bug fix                                       |
| `docs`     | documentation only                              |
| `style`    | formatting, whitespace (no logic change)        |
| `refactor` | code change that is neither a fix nor a feature |
| `test`     | adding or fixing tests                          |
| `build`    | Makefile, compiler flags, dependencies          |
| `chore`    | housekeeping (`.gitignore`, configs, ...)       |

### Good / bad

| ❌ bad            | ✅ good                                     |
|-------------------|---------------------------------------------|
| `gitignore`       | `chore: add .gitignore`                     |
| `Add: main.cpp`   | `feat: add main entry point and Makefile`   |
| `fixed stuff`     | `fix(parser): handle empty input line`      |
| `Update README.`  | `docs(readme): describe build steps`        |

Optional body (blank line after the summary) explains *why*.
Breaking change: add `!` → `feat(api)!: rename tree node fields`.

**Keep the message honest to the diff** — one logical change per commit.
If the summary needs "and", consider splitting it.

**No AI co-authors.** Commits are authored by us only: no `Co-authored-by` line naming an
AI tool (it links the commit to the tool's GitHub account and lists it among the
contributors). How AI was used goes in the README. CI fails a PR with a Claude co-author.
To keep Claude Code from adding it, put this in `~/.claude/settings.json`:

```json
"includeCoAuthoredBy": false,
"attribution": { "commit": "", "pr": "" }
```

## Branch names

```
<type>/<short-name>
```

Examples: `feat/tree-printer`, `fix/makefile-flags`, `docs/commit-guide`.
Not: `anton`, `test`, `my-branch`.

## Workflow

1. Create a branch from the latest `origin/main`: `./create-branch.sh feat/tree-printer`
   (without an argument it asks for the name). It checks the name, creates the branch
   and pushes it to `origin`.
2. Commit using the format above and push.
3. Open a pull request into `main`. The template starts with `Closes #`: add the issue
   number, so merging the PR closes the issue. CI runs `gitinette` and the unit tests on it.
4. After review and green checks, merge it on GitHub with **Create a merge commit**
   (not squash or rebase). **Don't commit directly to `main`.**
5. To undo a merged PR, use the **Revert** button on the PR: it opens a new PR
   with the revert, so the revert goes through review and CI as well.

The backlog issues are titled with the branch name to use, e.g. `feat/byte-writer`.

## Fixing mistakes

Rename a branch:

```bash
git branch -m anton feat/initial-setup
```

Reword the last commit:

```bash
git commit --amend -m "chore: add .gitignore"
```

Reword older commits, e.g. to drop a `Co-authored-by` line (opens an editor;
change `pick` → `reword`):

```bash
git rebase -i --root
```

After rewriting history that was already pushed:

```bash
git push --force-with-lease
```

⚠️ Only rewrite history on branches nobody else has pulled.
