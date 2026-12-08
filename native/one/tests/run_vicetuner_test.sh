#!/bin/bash
# Host test of what ViceTuner's config.txt says and what clashes with our frame generation (native/one/vicetuner.h).
#   bash native/one/tests/run_vicetuner_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -o "$B/vicetuner_test" \
  "$HERE/vicetuner_test.c"
"$B/vicetuner_test"
