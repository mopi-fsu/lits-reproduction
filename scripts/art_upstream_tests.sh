#!/usr/bin/env bash
# Build and run libart's own test suite at the pinned commit.
# Needs git, a C compiler, and libcheck (macOS: brew install check;
# Debian/Ubuntu: apt install check). Works in a temporary directory.
set -euo pipefail

commit=301046804af165269e37da6725f5a4aec9ecc881
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

git clone --quiet https://github.com/armon/libart.git "$work/libart"
git -C "$work/libart" checkout --quiet "$commit"

if command -v pkg-config >/dev/null && pkg-config --exists check; then
    check_flags=$(pkg-config --cflags --libs check)
elif command -v brew >/dev/null && [[ -d $(brew --prefix check 2>/dev/null) ]]; then
    prefix=$(brew --prefix check)
    check_flags="-I$prefix/include -L$prefix/lib -lcheck"
else
    echo "libcheck not found; install it first" >&2
    exit 1
fi

cd "$work/libart" # The tests open tests/words.txt and tests/uuid.txt.
# shellcheck disable=SC2086
${CC:-cc} -std=c99 -D_GNU_SOURCE -O2 -Isrc src/art.c tests/runner.c $check_flags \
    -o art_tests
./art_tests
