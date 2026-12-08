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
    echo "Working tree is not clean. Commit or stash changes before reverting." >&2
    exit 1
fi

current_branch=$(git branch --show-current)
if [[ -z "$current_branch" || "$current_branch" != "main" ]]; then
    echo "You must be on main to revert a merge. Currently on: $current_branch" >&2
    exit 1
fi

while true; do
    read -r -p "Branch to revert (or its merge commit hash): " target
    if [[ -z "$target" ]]; then
        echo "Target cannot be empty." >&2
        continue
    fi

    if [[ "$target" =~ ^[0-9a-f]{7,40}$ ]]; then
        merge_commit="$target"
    elif valid_branch_name "$target"; then
        merge_commit=$(git log --all --oneline --grep="merge $target" --pretty=format:%H | head -1 || true)
        if [[ -z "$merge_commit" ]]; then
            merge_commit=$(git log main --oneline --merges --pretty=format:"%H %s" | grep -F " merge " | grep -F "$target" | head -1 | awk '{print $1}' || true)
        fi
        if [[ -z "$merge_commit" ]]; then
            echo "Could not find merge commit for branch '$target'. Try specifying the commit hash." >&2
            continue
        fi
    else
        echo "Invalid branch name or commit hash." >&2
        continue
    fi

    if ! git rev-parse --verify "$merge_commit^@" >/dev/null 2>&1; then
        echo "Commit '$merge_commit' not found or is not a merge commit." >&2
        continue
    fi

    merge_parents=$(git rev-list "$merge_commit^@" | wc -l)
    if [[ "$merge_parents" -lt 2 ]]; then
        echo "Commit '$merge_commit' is not a merge commit (expected 2+ parents)." >&2
        continue
    fi

    break
done

git fetch origin
if ! git merge-base --is-ancestor "$merge_commit" main; then
    echo "Commit '$merge_commit' is not on main." >&2
    exit 1
fi

merge_subject=$(git log -1 --format=%s "$merge_commit")
echo "Will revert: $merge_commit - $merge_subject"

read -r -p "Confirm revert [y/N]: " confirm
if [[ ! "$confirm" =~ ^[yY]$ ]]; then
    echo "Revert cancelled." >&2
    exit 1
fi

revert_message="revert: undo merge of $(git log -1 --format=%s "$merge_commit" | sed 's/^merge: //')"
git revert -m 1 --no-edit "$merge_commit" || {
    echo "Revert failed. Resolve conflicts manually with 'git revert --continue' or abort with 'git revert --abort'." >&2
    exit 1
}

git commit --amend -m "$revert_message"
echo "Reverted '$merge_commit'. Run 'git push origin main' when ready."
