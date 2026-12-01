#!/bin/bash
# Host test of game_data_dir.h: builds fake sandboxes in a temporary directory and checks which folder the game's
# /data resolves to, and that the link is only made when the sandbox has no data. Needs cc or clang, no PS5 SDK.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
# GCC's -Wformat-truncation fires on every path join here (the buffers are far larger than any real /data path), and
# clang does not know the flag: add it only where it exists.
WARN=""
if echo 'int main(void){return 0;}' | $CC -Werror -Wno-format-truncation -x c -o /dev/null - 2>/dev/null; then
  WARN="-Wno-format-truncation"
fi
$CC -std=gnu11 -O1 -Wall -Wextra -Werror $WARN -o "$B/t" "$HERE/game_data_test.c"
"$B/t"
