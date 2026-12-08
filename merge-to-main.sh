#!/usr/bin/env bash
set -euo pipefail

valid_branch_name() {
    local name=$1
    [[ "$name" =~ ^(feat|fix|chore|refactor|test|docs|style|perf|build|ci|revert)/[[:alnum:]_.-]+(/[[:alnum:]_.-]+)*$ ]] \
        && git check-ref-format --branch "$name" >/dev/null 2>&1
}

repo_root=$(git rev-parse --show-toplevel)
cd "$repo_root"

if [[ -n "$(git status --porcelain)" ]]; then
    echo "Working tree is not clean. Commit or stash changes before merging." >&2
    exit 1
fi

feature_branch=$(git branch --show-current)
if [[ -z "$feature_branch" || "$feature_branch" == "main" ]]; then
    echo "Switch to the feature branch you want to merge, not main or detached HEAD." >&2
    exit 1
fi
if ! valid_branch_name "$feature_branch"; then
    echo "Branch '$feature_branch' does not follow the <type>/<name> convention." >&2
    exit 1
fi

git fetch origin
if ! git show-ref --verify --quiet refs/remotes/origin/main; then
    echo "Remote-tracking branch origin/main was not found." >&2
    exit 1
fi
if ! git merge-base --is-ancestor origin/main "$feature_branch"; then
    echo "Rebase this branch on origin/main, then rerun this script:" >&2
    echo "  git rebase origin/main" >&2
    exit 1
fi
if [[ "$(git rev-list --count "origin/main..$feature_branch")" -eq 0 ]]; then
    echo "Branch '$feature_branch' has no commits to merge into main." >&2
    exit 1
fi
if ! git show-ref --verify --quiet refs/heads/main \
    || ! git merge-base --is-ancestor main origin/main; then
    echo "Local main is missing or is not a fast-forward of origin/main." >&2
    echo "Resolve local main before merging the feature branch." >&2
    exit 1
fi

branch_type=${feature_branch%%/*}
branch_scope=${feature_branch#*/}
branch_scope=${branch_scope//\//-}
default_message="$branch_type: merge $branch_scope"
read -r -p "Merge commit message [$default_message]: " merge_message
merge_message=${merge_message:-$default_message}

if [[ ! "$merge_message" =~ ^(feat|fix|chore|refactor|test|docs|style|perf|build|ci|revert)(\([[:alnum:]_./-]+\))?!?:\ .+ ]]; then
    echo "Merge commit message must follow Conventional Commits." >&2
    exit 1
fi

git switch main
git merge --ff-only origin/main
if ! git merge-base --is-ancestor main "$feature_branch"; then
    git switch "$feature_branch"
    echo "origin/main advanced beyond this branch. Rebase and rerun the script." >&2
    echo "  git rebase origin/main" >&2
    exit 1
fi

git merge --no-ff -m "$merge_message" "$feature_branch"
echo "Merged '$feature_branch' into local main."

read -r -p "Push to origin/main? [Y/n]: " push_confirm
push_confirm=${push_confirm:-Y}
if [[ "$push_confirm" =~ ^[yY]$ ]]; then
    git push origin main
    echo "Pushed to origin/main."
else
    echo "Push skipped. Run 'git push origin main' manually when ready."
fi
