# Firmware 10.20

One console, 2026-11-30. Raw firmware `0x10200006`, profile key `0x10200000`.
Read-only `fwprobe` runs only, with no frame generation session yet, so the profile keeps `tested = 0`.

## Read-only probes

| Run | PSSR check | Code fingerprint | Game check | Allocator slot at arm | After 240 s |
|---|---|---|---|---|---|
| `ps5-fwprobe-20261130-121315.txt` | unpatched import stub | `86817823e4ec3798` | FAIL | `0x80028d670` (resolved) | unchanged |
| `ps5-fwprobe-20261130-125010.txt` | `31 c0 c3` (`pssroff.elf`) | `f0dbef4206a1328c` | PASS | `0x80028d670` (resolved) | unchanged |

`ps5-fwprobe-history.txt` records the same allocator address for both of the first two runs.

- **Game check.** This console's backport leaves the PSSR availability check (`eboot+0x8f67550`) as the original
  import stub. `native/tools/fp_solve.c` on `ps5-fwprobe-regions.txt` (from the failing run) finds a single match:
  `31 c0 c3` over the stub's first three bytes, the rest unchanged. That is the "PSSR off" patch, so every other
  checked byte matches the build the addresses are for. With `pssroff.elf` running, the game check passes.
- **Upscaler.** In both runs the active upscaler is the fallback (`eboot+0xb3d2db0`, vtable `eboot+0xa34c4e0`), the
  one the frame generation reads its motion vectors from.
- **Allocator.** The second allocator's GOT slot (`eboot+0xa3eb400`) is already resolved when m2inj arms, to
  `0x80028d670`, and does not change. 13.00's `0x800299610` is mapped on this firmware but is none of the memory
  functions. The row keeps the probe's fallback `0x80028d670` (both runs agree); it is only used if the slot is
  ever lazy at arm.
- **Required functions.** `sceKernelAllocateDirectMemory` and `sceKernelMapDirectMemory` both resolve.

## Setup needed

Apply **"PSSR off"** before launching the game: the `patches/PPSA38500.xml` entry, or `native/patch/pssroff.elf`.

## Still to do

A full frame generation session on this firmware before setting `tested = 1`.
