#!/bin/bash
# Host test of the "did not start" reason (native/one/module_reason.h). Needs gcc or clang.
#   bash native/one/tests/run_module_reason_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -o "$B/module_reason_test" \
  "$HERE/module_reason_test.c"
"$B/module_reason_test"
