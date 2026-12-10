#!/usr/bin/env bash
# Create a feature branch from the latest origin/main and push it.
# Usage: ./create-branch.sh [<type>/<name>]    (asks for the name if it is not given)
set -euo pipefail

name_re='^(feat|fix|chore|refactor|test|docs|style|perf|build|ci|revert)/[[:alnum:]_.-]+(/[[:alnum:]_.-]+)*$'

die() { echo "$*" >&2; exit 1; }

cd "$(git rev-parse --show-toplevel)"

if ! git diff --quiet || ! git diff --cached --quiet; then
    die "You have uncommitted changes. Commit or stash them first."
fi

branch=${1:-}
while [[ ! "$branch" =~ $name_re ]] || ! git check-ref-format --branch "$branch" >/dev/null 2>&1; do
    [[ -n "$branch" ]] && echo "Invalid name '$branch'. Use <type>/<name>, e.g. feat/byte-writer." >&2
    [[ -t 0 ]] || exit 1
    read -r -p "New branch name (<type>/<name>): " branch
done

git fetch --quiet origin main
if git show-ref --quiet "refs/heads/$branch" || git ls-remote --exit-code --heads origin "$branch" >/dev/null; then
    die "Branch '$branch' already exists locally or on origin."
fi

git switch --no-track -c "$branch" origin/main
git push --quiet -u origin "$branch" \
    || echo "Push failed; the branch exists locally. Push it later with: git push -u origin $branch" >&2
echo "On '$branch', based on origin/main."
