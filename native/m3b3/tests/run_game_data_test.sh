#!/bin/bash
# Host test of game_data_dir.h: builds fake sandboxes in a temporary directory and checks which folder the game's
# /data resolves to, and that the link is only made when the sandbox has no data. Needs cc or clang, no PS5 SDK.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
# No -Wno-format-truncation: the test's buffers are large enough for every fake path, and the header checks the
# names that do not fit its record. GCC strict and clang strict must both pass.
$CC -std=gnu11 -O1 -Wall -Wextra -Werror -o "$B/t" "$HERE/game_data_test.c"
"$B/t"
