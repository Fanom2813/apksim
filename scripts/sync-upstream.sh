#!/usr/bin/env bash
# Bring upstream (aglose/apksim) fixes into this fork's main, keeping the fork's own commits.
# Merges (never rebases or force-pushes), so the fork's history stays intact. On a conflict it
# aborts and leaves main exactly as it was. Usage: scripts/sync-upstream.sh [--push]
set -euo pipefail
cd "$(dirname "$0")/.."
git remote get-url upstream >/dev/null 2>&1 || git remote add upstream https://github.com/aglose/apksim.git
[ "$(git rev-parse --abbrev-ref HEAD)" = main ] || { echo "switch to main first"; exit 1; }
[ -z "$(git status --porcelain --untracked-files=no)" ] || { echo "commit or stash your changes first"; exit 1; }
git fetch upstream
n=$(git rev-list --count HEAD..upstream/main)
[ "$n" -gt 0 ] || { echo "Already up to date with upstream."; exit 0; }
echo "$n new upstream commits:"; git log --oneline HEAD..upstream/main | head -20
tag="pre-sync-$(date +%Y%m%d-%H%M%S)"; git tag "$tag"   # local safety net
if ! git merge --no-edit upstream/main; then
  echo "CONFLICT in: $(git diff --name-only --diff-filter=U | tr '\n' ' ')"
  git merge --abort; echo "Aborted; main is unchanged (tag $tag)."; exit 1
fi
echo "Merged. Rebuild: scripts/build.sh && scripts/train.sh (and scripts/build-native.sh if native/ changed)."
[ "${1:-}" = --push ] && git push origin main || echo "Not pushed. Run: git push origin main"
