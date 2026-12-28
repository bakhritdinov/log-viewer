#!/bin/sh
# clang-tidy over the project's own sources (src/), one process per file, in
# parallel; fails on any finding. Run after a build: moc output and the QML
# type registrations must exist.
#
#   tools/lint/tidy.sh <build dir> [clang-tidy] [base ref]
#
# With a base ref (a pull request's target) only the .cpp files changed since
# it are checked, unless a header changed: then every file is.
set -eu
build=${1:?build directory}
tidy=${2:-clang-tidy}
base=${3:-}
root=$(cd "$(dirname "$0")/../.." && pwd)
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
cd "$root"

files=$(git ls-files 'src/*.cpp')
if [ -n "$base" ]; then
    changed=$(git diff --name-only --diff-filter=d "$base"...HEAD -- 'src/*.cpp' 'src/*.h')
    if ! printf '%s\n' "$changed" | grep -q '\.h$'; then
        files=$(printf '%s\n' "$changed" | grep '\.cpp$' || true)
    fi
fi
[ -n "$files" ] || { echo "clang-tidy: no C++ changes"; exit 0; }
echo "clang-tidy: $(printf '%s\n' "$files" | wc -l | tr -d ' ') file(s)"
printf '%s\n' "$files" | xargs -P "$jobs" -n 1 "$tidy" -p "$build" --quiet --warnings-as-errors='*'
