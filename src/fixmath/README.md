# src\fixmath: the game's math library

The math functions the game, the Luau scripts and the layer call (`sin`, `cosf`, `pow`, `atan2f`, ...), compiled from C into
the game's exe, so every PC computes the same bits from the same inputs.

## Why (design-principles D1; plan K13; ledger DCO2-NEW-coop-s7-fixed-math)
Before this, the exe imported 53 math functions from Windows' `ucrtbase.dll`. That runtime picks its code by the CPU: on a CPU
with FMA3 it takes one path, on one without (or with `_set_FMA3_enable(0)`) another, and the two round differently. On the
first PC measured, 200,000 inputs each: `sin` 1,900 differ, `cos` 1,977, `tan` 5,111, `exp` 277, `pow` 243, `logf` 7,
`log10f` 49. A different Windows build may also ship a different `ucrtbase`. Two PCs in one world then step it apart.

## How it is linked (src\fixmath.cmake)
A static library, `coop_fixmath`, on `ct_options`' link line: the linker takes the first definition of a name, so ours wins
before the runtime's import library for every C math name the game, Luau (its VM, its compiler's constant folding, its
code generator's helper table) and the layer call. No seam and no recipe: the game's source is untouched. Its own flags:
`-ffp-contract=off` (no fused multiply-add, the very difference it removes), `-fno-builtin`, `-fno-lto` (its code is
compiled once, as written, never re-folded into a caller), no `-march` (SSE2 baseline; SSE's IEEE operations give the same
bits on every x86-64). `sqrt` and `sqrtf` are the SSE instructions (IEEE exact). modules.toml marks it `beneath`: it
includes nothing of ours and no game header (modlint), and dllshape reads it as the toolchain's.

The guard: dllshape's `runtime_math` refuses an exe that imports any math function from the C runtime (`ucrtbase`,
`msvcrt`, `api-ms-win-crt-*`), names `_set_FMA3_enable` or `_get_FMA3_enable`, or defines a long double math function.

## Where it came from
musl 1.2.5's `src/math` (generic C, no assembly) and `src/internal/libm.h`, MIT (COPYRIGHT, musl's own, beside this file).
Tarball `musl-1.2.5.tar.gz` from musl.libc.org, SHA-256 `a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4`;
every file taken compared byte for byte with git.musl-libc.org's v1.2.5 snapshot. The `.c` and `*_data.h` files are musl's,
unedited.

Ours (each says so in its first line): `libm.h` (musl's without its long double shapes, plus an SSE check), `atomic.h`
(`a_clz_64` only), `include\math.h`, `include\fenv.h`, `include\features.h` (the few lines of musl's headers these files
need, with Windows' signatures), `sqrt.c` (the SSE instructions), `ms_names.c` (`_hypot`, `_hypotf`, `_copysign`,
`_nextafter`, `_logb`: the runtime's own names some code calls).

Left out on purpose: every long double function (the x87's 80 bits; nothing in the exe calls one, and dllshape refuses one
coming back), `fmaf` (nothing calls it), `nearbyint` and the `fenv` functions (the game never changes the rounding mode).
`errno` is never set (musl's `__math_*` helpers return the IEEE result only; the port reads `errno` only after file, pipe
and folder calls).

## Changing it
- A function the exe newly imports (dllshape names it): add musl 1.2.5's file for it, unedited, and its prototype in
  `include\math.h`.
- Any change to any function's result (a new musl version, an edited file) is a new math: bump `MathMode` in
  `src\session\hello.hpp` (`kFixed1` is this library as it is now), so copies on two versions are told before they meet.
- `test_math.py` prints the digest of 54 functions over 8,192 inputs each; the row's `DIGEST` is the bits every PC must give.
