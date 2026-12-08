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

## Branch names

```
<type>/<short-name>
```

Examples: `feat/tree-printer`, `fix/makefile-flags`, `docs/commit-guide`.
Not: `anton`, `test`, `my-branch`.

## Workflow

1. Branch off `main`: `git switch -c feat/tree-printer main`
2. Commit using the format above.
3. Merge into `main` via a merge commit / PR — **don't commit directly to `main`**
   (only tiny non-breaking fixes like typos are tolerated there).

The helper scripts automate this workflow:

- `./create-branch.sh` prompts for a branch name, validates it, updates `main`
  from `origin/main` using a fast-forward-only update, then creates the branch.
- `./merge-to-main.sh` must be run from a clean feature branch that has been
  rebased on `origin/main`. It prompts with a Conventional Commit merge-message
  suggestion, then creates a local `--no-ff` merge commit on `main`. It does not
  push. If your workflow requires a PR, merge it there using a merge commit
  without squashing instead of using this local merge script.

## Fixing mistakes

Rename a branch:

```bash
git branch -m anton feat/initial-setup
```

Reword the last commit:

```bash
git commit --amend -m "chore: add .gitignore"
```

Reword older commits (opens an editor; change `pick` → `reword`):

```bash
git rebase -i --root
```

After rewriting history that was already pushed:

```bash
git push --force-with-lease
```

⚠️ Only rewrite history on branches nobody else has pulled.
