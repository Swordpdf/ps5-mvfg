#!/bin/bash
# In the mvfg-mreplay image: compile the MOTION passes the replay runs from the live mvfg.comp, the same way
# gen_mvfg_spv_h.sh does for the console (glslang, spirv-opt -Os), and the host. OUT (default build) + MVFG_DEFS allowed.
set -euo pipefail
cd "${MREPLAY_REPO:-$(dirname "$0")/../../..}"
O=native/tools/mreplay/${OUT:-build}
mkdir -p "$O"
for p in 1 2 3 4 5 6 10; do
  glslangValidator -V --target-env vulkan1.1 -DPASS=$p ${MVFG_DEFS:-} -o "$O/raw$p.spv" native/m3b3/mvfg.comp > "$O/p$p.log" || { cat "$O/p$p.log"; exit 1; }
  spirv-opt -Os --strip-debug --target-env=vulkan1.1 "$O/raw$p.spv" -o "$O/mvfg$p.spv"
done
if [ ! -x native/tools/mreplay/mreplay ] || [ native/tools/mreplay/mreplay.cpp -nt native/tools/mreplay/mreplay ]; then
  g++ -O2 -std=c++17 -o native/tools/mreplay/mreplay native/tools/mreplay/mreplay.cpp -lvulkan
fi
echo "mreplay: shaders in $O"
