# MOTION replay: glslang + spirv-opt (as gen_mvfg_spv_h.sh), a C++ compiler, and Mesa's CPU Vulkan driver (lavapipe).
#   docker build -t mvfg-mreplay native/tools/mreplay
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        glslang-tools spirv-tools g++ libvulkan-dev mesa-vulkan-drivers python3 python3-numpy python3-pil \
    && rm -rf /var/lib/apt/lists/*
ENV VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
