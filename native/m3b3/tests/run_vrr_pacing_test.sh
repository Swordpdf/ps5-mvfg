#!/bin/bash
# Host test of VRR pacing's arithmetic (native/m3b3/vrr_pacing.h). Needs gcc or clang.
#   bash native/m3b3/tests/run_vrr_pacing_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -o "$B/vrr_pacing_test" "$HERE/vrr_pacing_test.c"
"$B/vrr_pacing_test"
