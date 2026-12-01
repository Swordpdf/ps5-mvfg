#!/bin/bash
# Host test of game_data_dir.h: builds fake sandboxes in a temporary directory and checks which folder the game's
# /data resolves to, and that the link is only made when the sandbox has no data. Needs cc or clang, no PS5 SDK.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
$CC -std=gnu11 -O1 -Wall -Wextra -Werror -o "$B/t" "$HERE/game_data_test.c"
"$B/t"
