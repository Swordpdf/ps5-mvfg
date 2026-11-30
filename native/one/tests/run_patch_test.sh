#!/bin/bash
# Host test of native/one/patches.inc: the game patches the one payload applies at launch. Needs a C compiler
# (cc/clang/gcc), no PS5 SDK and no shader compiler.
#   bash native/one/tests/run_patch_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
FLAGS=$(mktemp -d /tmp/ps5fg-patch.XXXXXX)  # short: patches.inc holds the path in 64 bytes
B=$(mktemp -d /tmp/ps5fg-patch-build.XXXXXX)
trap 'rm -rf "$FLAGS" "$B"' EXIT
"$CC" -O1 -Wall -Wextra -Werror -DGP_FLAG_DIR="\"$FLAGS\"" \
  -o "$B/patch_test" "$HERE/patch_test.c"
"$B/patch_test"
# the same suite on the base build (SF_POOL_BYTES=0): it must apply the GPU memory patch by itself
"$CC" -O1 -Wall -Wextra -Werror -DGP_FLAG_DIR="\"$FLAGS\"" -DM3B3C_SF_POOL_BYTES=0ULL \
  -o "$B/patch_test_base" "$HERE/patch_test.c"
"$B/patch_test_base"
