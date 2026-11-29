#!/usr/bin/env python3
"""patch_lsfg_lazy.py - LSFG's compute pipelines are compiled on first use, not when the chain is built.

LsfgPass compiled its pipeline in its constructor, so building the chain compiled all ~76 of them (~6 s on a base PS5)
on every launch - also in the motion-vector build, which uses LSFG's ring and output images but never its passes.
Each pass now keeps the shader module and entry point and compiles in its first BindPipeline (the frame worker's
thread). A session that never runs LSFG skips the compiles; switching to LSFG live costs them once, then.

Run AFTER patch_common.py (it matches the line patch_common.py marks), on the /tmp work copy. setup.sh runs it.
"""
import sys

def patch(path, pairs):
    text = open(path).read()
    for old, new in pairs:
        n = text.count(old)
        if n != 1:
            sys.exit(f"FAIL {path}: anchor matched {n}x: {old[:70]!r}")
        text = text.replace(old, new)
    open(path, "w").write(text)

patch("/tmp/lsfg-src/lsfg_common.h", [(
    "\tPipelineLayout pipeline_layout;\n\tPipeline pipeline;\n",
    "\tPipelineLayout pipeline_layout;\n"
    "\tmutable Pipeline pipeline; // compiled in the first BindPipeline (patch_lsfg_lazy.py)\n"
    "\tconst Device* lazy_device{};\n"
    "\tVkShaderModule lazy_module{};\n"
    "\tconst char* lazy_entry{};\n"
    "\tu32 lazy_id{};\n")])

patch("/tmp/lsfg-src/lsfg_common.cpp", [
    ("\tconst bool was_ok = device.Ok();\n"
     "\tpipeline = CreateComputePipeline(device, *pipeline_layout, shaders.Get(shader_id), shaders.EntryPoint(shader_id));\n"
     "\tlsfg_mark(42);\n"
     "\tif (was_ok && !device.Ok())\n"
     "\t\tdevice.error += \" for shader \" + std::to_string(shader_id);\n",
     "\t// the pipeline itself is compiled in the first BindPipeline (patch_lsfg_lazy.py)\n"
     "\tlazy_device = &device;\n"
     "\tlazy_module = shaders.Get(shader_id);\n"
     "\tlazy_entry = shaders.EntryPoint(shader_id);\n"
     "\tlazy_id = shader_id;\n"
     "\tlsfg_mark(42);\n"),
    ("\tcmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_COMPUTE, *pipeline);\n",
     "\tif (!pipeline && lazy_device)\n"
     "\t{\n"
     "\t\tconst bool was_ok = lazy_device->Ok();\n"
     "\t\tpipeline = CreateComputePipeline(*lazy_device, *pipeline_layout, lazy_module, lazy_entry);\n"
     "\t\tif (was_ok && !lazy_device->Ok())\n"
     "\t\t\tlazy_device->error += \" for shader \" + std::to_string(lazy_id);\n"
     "\t}\n"
     "\tcmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_COMPUTE, *pipeline);\n"),
])
print("patched lsfg_common.h/.cpp: LsfgPass compiles its pipeline on first use")
