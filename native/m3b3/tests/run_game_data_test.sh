#!/bin/bash
# Host test of game_data_dir.h: builds fake sandboxes in a temporary directory and checks which folder the game's
# /data resolves to, and that the link is only made when the sandbox has no data. Needs cc or clang, no PS5 SDK.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
# game_data_dir.h builds its paths with game_path(), which checks the length; the test's own fake paths use snprintf
# with buffers larger than any real /data path, which is where GCC's -Wformat-truncation still fires.
WARN=""
if echo 'int main(void){return 0;}' | $CC -Werror -Wno-format-truncation -x c -o /dev/null - 2>/dev/null; then
  WARN="-Wno-format-truncation"
fi
$CC -std=gnu11 -O1 -Wall -Wextra -Werror $WARN -o "$B/t" "$HERE/game_data_test.c"
"$B/t"
