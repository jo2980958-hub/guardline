#!/bin/sh
# Make a single-commit copy of this repo for publishing (nothing is pushed).
#   GL_AUTHOR="Name <email>" tools/publish-copy.sh <empty-or-new dir> ["Name <email>"]
# Default identity: guardline <guardline@users.noreply.github.com>.
# Copies the files git tracks at HEAD, minus the internal working notes
# (review notes, progress log, finish status, publish notes, submission drafts),
# into <dir> and commits them once. Run the build in <dir> before pushing it.
set -eu
src=$(cd "$(dirname "$0")/.." && pwd)
out=$1; author=${2:-}
[ -e "$out" ] && [ -n "$(ls -A "$out" 2>/dev/null)" ] && { echo "$out is not empty" >&2; exit 1; }
mkdir -p "$out"
cd "$src"
git archive --format=tar HEAD | tar -x -C "$out"
for f in PROGRESS.md FINISH-STATUS.md PUBLISH.md SUBMIT-READY.md; do [ -e "$out/$f" ] && rm "$out/$f"; done
find "$out" -maxdepth 1 -name 'REVIEW-round*.md' -type f -exec rm {} +
[ -d "$out/submission" ] && rm -r "$out/submission"
cd "$out"
git init -q -b main
git add -A
# Identity of the publishing account: GL_AUTHOR="Name <email>" or the second argument.
author=${author:-${GL_AUTHOR:-guardline <guardline@users.noreply.github.com>}}
name=${author% <*}; email=$(echo "$author" | sed 's/.*<\(.*\)>.*/\1/')
GIT_AUTHOR_NAME=$name GIT_AUTHOR_EMAIL=$email GIT_COMMITTER_NAME=$name GIT_COMMITTER_EMAIL=$email \
  git -c user.name="$name" -c user.email="$email" commit -q -m "Stop-line driver, vision permit path and test bench"
echo "single-commit copy at $out ($(git ls-files | wc -l) files)"
