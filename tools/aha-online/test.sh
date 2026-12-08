#!/bin/bash
# Host test of aha_core (gcc): bash tools/aha-online/test.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
gcc -O1 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -fno-sanitize-recover=all \
    "$HERE/test_core.c" "$HERE/aha_core.c" "$HERE/icons.c" -o "$OUT/test_core"
"$OUT/test_core"
