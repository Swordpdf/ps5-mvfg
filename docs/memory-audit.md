# Memory audit: where the pool goes, and what could still be saved

Notes from a read-through of main at `fbf7729` (V0.10 TEST 5T), written 2026-12-08. **Nothing in this file is
implemented.** It lists candidates for Sword to accept, reject or reorder. The savings already written are in
PR #250 (ring sized for the render, one staging arena).

How to read it: "checked" means the lines were read in the source for this note. "Not checked" means the claim comes
from a wider read-through and should be confirmed before anyone relies on it. Line numbers are for `fbf7729`.

## Baseline

One run on a PS5 Pro (11.60), 4K output, PSSR 35 % (1344x756 render), MOTION, sharpening on, with PR #250's commits
and no Lossless.dll (so LSFG's own pipelines and chain were not built). From `ps5-worker.txt`:

- pool 786 MiB, the driver's share 722
- VMA holds 448 MiB in 3 blocks, 423 MiB allocated

| What | MiB | When |
|---|---|---|
| Frame ring, three 4K frames | 96 | bring-up |
| Output images, four 4K (2 targets x 2 generated frames) | 128 | bring-up |
| MOTION's buffers (ring at the render size + UI masks) | 79 | bring-up |
| Menu and FM radio | 24 | bring-up |
| Sharpening pass, three 4K pictures | 96 | first use |

Not measured: a base PS5, FSR3, and LSFG with the DLL present.

## Candidates, in suggested order

### 1. Second pair of output images only when two frames are generated - 64 MiB

`patch_lsfg_multigen.py:72` creates `m_outs[t][g]` for both generated frames at bring-up. A session that only ever
generates one frame per real one (every base PS5, any 60 Hz screen) never writes the `g == 1` pair: two 4K images,
64 MiB.

- `g_gens` is live (`loop_label_inline.inc:63`, the `gens0` / `gens1` switches), so the pair cannot simply be dropped.
  It would be created the first time two frames are asked for.
- The pool never gives memory back, so once created it stays; a failed late allocation has to fall back to one frame.
- Checked: the allocation site and that `g_gens` changes live. Not checked: every reader of `OutputView(1, t)`.
- Size of change: the patch script plus a guard in the loop, about 30 lines.

### 2. Sharpening with two pictures instead of three - 32 MiB

`post_rcas.inc` allocates three 4K pictures and already runs with two when the third does not fit
(`post_rcas.inc:252`, the "2-picture fallback" at `:345` and `:622`). When MOTION or FSR3 is sharpened once, the third
picture is only scratch for the older path.

- Making two the default where the once path is used saves one picture.
- Not checked: that a picture is never read by the present thread while the next frame writes it. That has to be
  shown before this is safe as a default; the fallback has only ever run after an allocation failure.

### 3. VMA block size - about 25 MiB

`lsfg_test.cpp:1807` fills `VmaAllocatorCreateInfo` without `preferredLargeHeapBlockSize`, so VMA uses its 256 MiB
default and progressive block sizes. The run above held 448 MiB for 423 allocated.

- Either set a smaller preferred block (32 to 64 MiB) or give the 4K images dedicated allocations. The dedicated path
  already exists as the out-of-memory fallback (`lsfg_test.cpp`, `fsr3.inc`, `post_rcas.inc`).
- More blocks means more driver allocations; the cap is `PS5VK_MAX_MEMORY_ALLOCATIONS` 4096 (`driver/ps5vk_private.h:118`).
- Checked: the field is not set anywhere; the cap. Not checked: how the slack moves with other block sizes.
- Size of change: one line.

### 4. LSFG's pipelines and chain only when LSFG is selected - size not measured

`lsfg_test.cpp:1957`: "LSFG's 76 pipelines are compiled above at every start, whatever the generator." MOTION and
FSR3 need the backend's frame ring and output images, not LSFG's shaders or its mipmap / alpha / beta / gamma / delta
images.

- Building those on the first `switches/lsfg`, the way FSR3 already defers its passes, would save their pool memory
  and the compile time for everyone on MOTION or FSR3.
- Invasive: `Backend::Create` would have to be split in the patch scripts.
- The pool cost of the chain was not measured (the baseline run had no DLL).

### 5. Menu canvases off the pool - about 10 MiB, probably not worth it

`menu_alloc_vma` (`menu.inc:1592`, called at `lsfg_test.cpp:2298`) takes `MENU_MEM_BYTES` (24.7 MB) from the pool at
bring-up. About 10 MiB of that is CPU-only canvas. Moving it to `aligned_alloc`, as the existing fallback
`menu_alloc` does, would take it from the game's heap instead, which is the tight one on a base PS5.

### 6. The module image

- `u_format_tests` (Mesa's pixel-format test vectors, 3.05 MB of read-only data, no code) is linked only because the
  compiler archive goes in with `--whole-archive`. Nothing refers to it. A change that drops it exists on our side
  and can be sent separately.
- The frame worker's stack is an 8 MiB static (`lsfg_test.cpp:272`). Not checked: how much of it is used; fill it
  with a pattern and read the high-water mark before shrinking it.
- `MOD_REGION_BYTES` is a fixed 32 MiB (`native/m2r/reg_shared.h:13`) for an image of about 28 MiB; it could follow
  the two items above.

## Needs a measurement before a decision

- **How much of the pool is used.** The pool request is `M3B3C_SF_POOL_BYTES` 0x50000000 (`m3b3c.c:556`) clamped to
  what is free, so the pool is "what is free", not "what is needed". Not checked: the driver appears to bump a
  used counter and never log it. Logging it at the end of bring-up and at the peak (sharpening, FSR3) would say
  whether a tail can be handed back, and how the "GPU memory -1 GiB" patch could be sized.
- **Compiler memory after bring-up.** Not checked: the 32 MiB arena and the 64 MiB heap chunk stay held for the
  session. Releasing them is risky: FSR3 and the sharpening pass compile later, and late direct-memory allocations
  from the module thread have failed on 13.00.
- **Guard passes compiled in MOTION mode.** `mvfg_init` builds all 14 passes; pass 9 (LSFG's guard, about 18k SPIR-V
  words) is only recorded after LSFG's passes. Deferring it saves compile time and peak, not pool memory.

## Looked at, nothing to save

- FSR3 allocates nothing until `switches/fsr3`; the sharpening pass allocates nothing until it is switched on.
- The recorder, frame capture and mv/ui capture share one staging arena, taken on first use (PR #250).
- The "copyin" buffers in the log are views bound over existing display buffers, not copies.
- The heat-haze effect takes its memory on first use; `dcbprobe` frees its dump buffer.

## Open questions for Sword

1. Is one generated frame the only mode a base PS5 will ever run? If yes, candidate 1 is a straight 64 MiB there.
2. Is the three-picture sharpening path still needed for anything but LSFG?
3. Would you take a lazy LSFG build (candidate 4), or is the pause on the first switch to LSFG not acceptable?
4. Which of these do you want as PRs, and in what order?
