#!/bin/bash
# In the ps5-mvfg-replay image (replay.py build runs it): compile the FSR3 passes the replay runs, from the live
# sources in native/m3b3/fsr3/ (same glslang flags as gen_fsr3_spv_h.sh), and the replay host.
# MOTION as well: mvfg.comp's passes the MOTION replay runs (same flags as gen_mvfg_spv_h.sh) and its host.
# Without Docker (REPLAY_NATIVE=1 in replay.py): REPLAY_ROOT is the repository, VULKAN_INC the Vulkan headers if the
# host has none of its own. MVFG_COMP=<file> compiles that mvfg.comp instead of the tree's, into MVFG_OUT (replay.py
# --comp: another branch's shader on the same captures).
set -euo pipefail
cd "${REPLAY_ROOT:-/work}"
O=native/tools/replay/build
mkdir -p "$O"
S=native/m3b3/fsr3
for s in fi_mv_prep fi_mv_scatter_keys fi_mv_scatter_write; do
  glslangValidator -V --target-env vulkan1.1 -o "$O/$s.spv" "$S/$s.comp" > "$O/$s.log" || { cat "$O/$s.log"; exit 1; }
done
# FSR3_SHADOW_MOVE=1: bit 17 (shadow_move) is compiled out of the console's resolve, but the replay can still try it
glslangValidator -V --target-env vulkan1.1 -DHW_HDR=1 -DFSR3_SHADOW_MOVE=1 -o "$O/fi_resolve_hw.spv" "$S/fi_resolve.comp" > "$O/hw.log" || { cat "$O/hw.log"; exit 1; }
glslangValidator -V --target-env vulkan1.1 -DHW_HDR=0 -DFSR3_SHADOW_MOVE=1 -o "$O/fi_resolve_sw.spv" "$S/fi_resolve.comp" > "$O/sw.log" || { cat "$O/sw.log"; exit 1; }
MO="${MVFG_OUT:-$O}"
mkdir -p "$MO"
for p in 0 1 2 3 4 5 6 7 10; do
  glslangValidator -V --target-env vulkan1.1 -DPASS=$p ${MVFG_DEFS:-} -o "$MO/mvfg$p.spv.raw" "${MVFG_COMP:-native/m3b3/mvfg.comp}" > "$MO/mvfg$p.log" || { cat "$MO/mvfg$p.log"; exit 1; }
  # optimised and validated as the console's header is (gen_mvfg_spv_h.sh): the replay runs the module the console compiles
  spirv-opt -Os --strip-debug --target-env=vulkan1.1 "$MO/mvfg$p.spv.raw" -o "$MO/mvfg$p.spv"
  spirv-val --target-env vulkan1.1 "$MO/mvfg$p.spv"
  rm -f "$MO/mvfg$p.spv.raw"
done
INC=${VULKAN_INC:+-I$VULKAN_INC}
for h in replay replay_mvfg; do
  if [ ! -x "$O/$h" ] || [ native/tools/replay/$h.cpp -nt "$O/$h" ]; then
    g++ -O2 -std=c++17 $INC -o "$O/$h" native/tools/replay/$h.cpp -lvulkan
  fi
done
echo "replay: shaders + hosts built in $O"
