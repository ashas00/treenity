#!/usr/bin/env bash
set -euo pipefail

valid_branch_name() {
    local name=$1
    [[ "$name" =~ ^(feat|fix|chore|refactor|test|docs|style|perf|build|ci|revert)/[[:alnum:]_.-]+(/[[:alnum:]_.-]+)*$ ]] \
        && git check-ref-format --branch "$name" >/dev/null 2>&1
}

repo_root=$(git rev-parse --show-toplevel)
cd "$repo_root"

while true; do
    read -r -p "New branch name (<type>/<name>): " branch_name
    if [[ -z "$branch_name" ]]; then
        echo "Branch name cannot be empty." >&2
        exit 1
    fi
    if ! valid_branch_name "$branch_name"; then
        echo "Invalid branch name. Use <type>/<name>, for example feat/topic-creation." >&2
        continue
    fi
    break
done

if [[ -n "$(git status --porcelain)" ]]; then
    echo "Working tree is not clean. Commit or stash changes before creating a branch." >&2
    exit 1
fi

git fetch origin
if git show-ref --verify --quiet "refs/heads/$branch_name" \
    || git show-ref --verify --quiet "refs/remotes/origin/$branch_name"; then
    echo "Branch '$branch_name' already exists locally or on origin." >&2
    exit 1
fi

git switch main
git merge --ff-only origin/main
git switch -c "$branch_name"
