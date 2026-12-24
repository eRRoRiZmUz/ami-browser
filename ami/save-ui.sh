#!/usr/bin/env bash
# Keep the window changes made in build/src: edited files go to ui.patch, new files to src/.
# build/ui.git holds the files as they were before Ami.
set -euo pipefail
cd "$(dirname "$0")/.."
git --git-dir=build/ui.git --work-tree=build/src diff --no-color --no-ext-diff > ami/ui.patch
for f in ami_google ami_sidebar ami_snapshot; do
  for e in cc h; do
    d=chrome/browser/ui/views/tabs/vertical
    mkdir -p "ami/src/$d"; cp "build/src/$d/$f.$e" "ami/src/$d/"
  done
done
grep -c '^diff' ami/ui.patch
