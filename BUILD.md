# Building ps5-mvfg

This is research code for a jailbroken PS5. There is no one-command build: the payload links a PS5 Vulkan driver
(included here) and is compiled with a PS5 payload SDK and LLVM toolchain that you must supply yourself. This file
lists every piece, what is in the repo, and the build order.

## License

The PS5 Vulkan driver in `driver/` is **GPL-3.0-or-later**, `Copyright (C) 2026 Mihawk-99`. Because the payload
links it, the combined work is GPL-3.0 as well; the repo ships under **GPL-3.0-or-later** (see `LICENSE`). Keep the
per-file `Copyright` / `SPDX-License-Identifier` headers intact in anything you redistribute.

## What is in the repo

| Part | Where | Notes |
|---|---|---|
| The payload (launch hook, loader, module) | `native/` | the code this project is about |
| PS5 Vulkan driver — source | `driver/*.c`, `driver/*.h`, `driver/Makefile` | 27 files, GPL-3.0 (Mihawk-99). A Mesa-derived Vulkan driver |
| PS5 Vulkan driver — prebuilt archives | `driver/prebuilt/lib/*.a`, `.../mesa-util/*.o` | ~46 MB; what the module links. Build from `driver/` on firmware 13.00 |
| LSFG frame-gen backend | `third_party/lsfg-vk/` | GPL-3.0, **third-party** (lsfg-vk + Eden Emulator Project), not this project's code |
| VKLoader + VMA | `native/m3b3/vkloader/` | the Vulkan loader shim and AMD VMA (MIT) |
| ps5-native-tool source | `native/tool/` | the module's SCE link step |

The `mesa-util` objects (`u_thread.o`, `anon_file.o`, `os_file.o`) are compiled from **Mesa** (MIT); the driver is
derived from Mesa.

## What you must supply

None of these are ours to redistribute — get them from their own sources and point the build at them:

1. **A PS5 payload SDK + LLVM 22**, for the payload (`native/one/build.sh`). It expects
   `PS5_PAYLOAD_SDK=$HOME/rps5/toolchain/ps5-payload-sdk` and `LLVM_BIN=$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin`
   (override both).
2. **The module toolchain**, for `native/m3b3/build-m3b3c.sh`: a prospero `clang++`/`ld.lld`/`llvm-objcopy` (the
   scripts default to the `-18` toolchain and `sdk285`; override `CC`, `LLD`, `OBJCOPY`, `PS5_PAYLOAD_SDK`).
3. **Vulkan headers** (Khronos) at `VULKAN_INC` (default `$HOME/build-328/3rdparty/vulkan/include`). VKLoader + VMA
   (AMD, MIT) are in the repo (`native/m3b3/vkloader/`), staged by `native/m3b3/setup.sh`.
4. **Lossless Scaling 3.2.2.0** — your own `Lossless.dll`, for the module's shaders. Put it at the repo root (the
   module build reads `$LOSSLESS_DLL`, default `<repo>/Lossless.dll`). It is a paid app; it is never committed.

The **LSFG backend sources** are now in the repo (`third_party/lsfg-vk/`, GPL-3.0, third-party); `setup.sh` uses
them automatically unless you override `LSFG_REF`.

## Build order

```bash
# 0. the SCE link tool (needs clang++ with C++20)
clang++ -O2 -std=c++20 native/tool/*.cpp -lz -o /tmp/g6mod/ps5-native-tool

# 1. the in-game module (links driver/prebuilt by default; set VK to use your own driver build)
G6_MULTIGEN=1 G6_INLINE=1 G6_MVFG=1 bash native/m3b3/build-m3b3c.sh

# 2. the one-file payload (VARIANT=120 or 60; add TESTER=1 and/or DIAG=1 as needed)
VARIANT=120 bash native/one/build.sh
```

The module build (`build-m3b3c.sh` → `setup.sh` → `build-lsfg.sh`) links the driver from `$VK`. By default `$VK` is
the owner's local `~/drv-203/ps5vk-133r57b-dbg` if present, otherwise this repo's `driver/prebuilt`. Set `VK` to
point at a driver you built yourself.

## Rebuilding the driver

`driver/` is the full driver source. Compiling it into the archives needs its own tree (Mesa build system, the PS5
graphics compiler, SDK bits) which is large and not included; the prebuilt archives in `driver/prebuilt/` are there
so you can link the payload without that. If you want to rebuild the driver, start from `driver/Makefile` and the
Mesa-derived layout.

## Building on another machine (verified)

A clean build of `gta6-fg-60-tester.elf` was made on x86_64 Arch Linux with only public pieces. What it took, besides
the repo and your `Lossless.dll`:

- **Toolchain:** LLVM **18.1.8** (the `clang+llvm-18.1.8-x86_64-linux-gnu-ubuntu-18.04` release) and the stock
  **ps5-payload-sdk v0.50**, for both the module and the payload; LLVM 22 and `sdk285` were not needed. v0.50's
  `target/lib` already has the `libSceAgc` / `libSceAgcDriver` stubs, `libc++.a`, `libc++abi.a` and `libunwind.a`.
  Point the scripts at them:

  ```bash
  export PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk          # v0.50
  export LLVM_BIN=/path/to/llvm18/bin PS5_CLANG=$LLVM_BIN/clang
  export LLD=$LLVM_BIN/ld.lld OBJCOPY=$LLVM_BIN/llvm-objcopy
  ```

- **Five files from PS5SX2** (github.com/Swordpdf/PS5SX2, verified at `6ca7271e90`), in the same layout:
  `ps5/proto/native/tooling/prospero-clang18`, `ps5/proto/native/tooling/native/{ps5-pie.ld,app_crt.cpp,app_cpp_runtime.cpp}`
  and `ps5/coreorbis/orbis-shims/ehframe.ld`. Set `NAT=<that>/proto/native` and `HERE_ORBIS=<that>/coreorbis`.
- **Vulkan headers:** PCSX2's `3rdparty/vulkan/include` (in PS5SX2), not the plain Khronos headers: `VKLoader.h`
  includes `vk_mem_alloc.h`, which lives there. Set `VULKAN_INC` to it.
- **ps5-native-tool on a host without GCC** (no `crtbeginS.o`, no libstdc++ headers), with LLVM's own runtime:

  ```bash
  R=$LLVM_BIN/../lib/x86_64-unknown-linux-gnu
  $LLVM_BIN/clang++ -O2 -std=c++20 -stdlib=libc++ -nostdlib++ -rtlib=compiler-rt -unwindlib=none -fuse-ld=lld \
    native/tool/*.cpp $R/libc++.a $R/libc++abi.a $R/libunwind.a -lz -lpthread -ldl -o /tmp/g6mod/ps5-native-tool
  ```

- **The 30->60 module** (`VARIANT=60`): `native/one/v60/vk.bin` is not in the repo. Build it with the module build's
  default flags (no `G6_*`), which is the display-paced LSFG module, then:

  ```bash
  bash native/m3b3/build-m3b3c.sh            # or setup.sh + build-lsfg.sh, to see their output
  mkdir -p native/one/v60 && cp native/m3b3/vk.bin native/one/v60/vk.bin
  VARIANT=60 TESTER=1 V60_MODULE_ANY=1 bash native/one/build.sh
  ```

  `build-m3b3c.sh` sends `setup.sh` and `build-lsfg.sh` to `/dev/null`; run those two by hand to see why a step fails.
- **The tester scrub check** fails when the builder's user name is also a word the payload uses (user `steam`: the
  payload tells players to copy the DLL "from its Steam folder"). It now prints each hit; allow known phrases with
  `SCRUB_ALLOW="from its Steam folder"`.

## Another console's game check fails ("A DIFFERENT BUILD")

The check hashes six code regions (`native/one/fingerprint.h`). A backport can change one of them without changing
anything the payload hooks: firmware 13.60's leaves the PSSR availability check (`0x8f67550`) as the game's PLT stub
where the 13.00 one has `xor eax,eax; ret`. To find out which region differs on a console:

1. Build and send `native/tools/fpdump/fpdump.c` (read-only), start the game, and copy `/data/mvfg-fpdump.txt` off.
2. Compare its regions with the dump's. If only a region nothing hooks differs, add its bytes to `VARIANTS` in
   `native/tools/eboot_fingerprint.py` and regenerate `fingerprint.h`; `checks.inc` accepts every `FP_HASHES` entry.

`native/tools/fpdump/allocprobe.c` (read-only) checks the other per-firmware assumption, m2inj's 13.00 fallback for the
second allocator (`0x800299610`): on 13.60 the game's slot is already resolved at launch, to that same address.

## Base PS5: the launch runs out of memory (measured)

On a base PS5 (13.60 backport, PPSA38500 01.002.001, 30->60 tester) the game check passes and m2inj registers the 6
buffers, then GTA VI aborts about 2 s later. The loader log (`report_memory` in `gta6fg.c`, m2inj's report now goes to
the same file) shows why:

| | base PS5, 13.60 |
|---|---|
| game direct memory (`sceKernelGetDirectMemorySize`) | 12,438 MiB |
| free after the game's early blocks (largest run) | 6,312 MiB |
| the game's single type-1 block (hook2 #1) | 6,236 MiB (`0x185c00000`) -> **rc `0x80020023`** |
| our 4 display buffers (`BUF_BYTES` x `NBUF`) | ~128 MiB, phys `0x182800000`-`0x18a780000` |

The 4 buffers land inside the run the 6.2 GiB block needs, and a base PS5 leaves only ~76 MiB of slack there, so the
game's startup allocation fails whatever the placement; the 30->60 path's ~1 GiB pool has no room either. On a PS5 Pro
the same block fits because the Pro gives games more direct memory (`GAME_TOP_BLOCK` at 13,506 MiB). Note: the block is
`0x185c00000` = 6,236 MiB (the `reg_shared.h` comments say 6,228). A base PS5 needs the game's own use to shrink
(e.g. a lower internal resolution, if it shrinks the early blocks - not measured) or a smaller footprint for the
buffers and the pool.

## Not included (and why)

- **The SDK / toolchain / Vulkan headers**: third-party or SDK material, not ours to ship.
- **`Lossless.dll`**: a paid app.
- **The full driver build tree** (~11 GB) and frame captures: too large and not needed to link the payload.
