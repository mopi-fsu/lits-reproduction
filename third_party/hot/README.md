# Vendored HOT (single-threaded)

Unmodified copy of the single-threaded Height Optimized Trie from
<https://github.com/speedskater/hot> (commit `96bf6fb7103b27e50e16a6026db8974c090ee84a`),
the implementation the LITS authors use for their HOT subtries.

| Upstream path | Here |
| --- | --- |
| `libs/hot/commons/include/hot/commons/` | `include/hot/commons/` |
| `libs/hot/single-threaded/include/hot/singlethreaded/` | `include/hot/singlethreaded/` |
| `libs/idx/content-helpers/include/idx/contenthelpers/` | `include/idx/contenthelpers/` |

License: ISC, see `LICENSE` (Copyright (c) 2018, Robert Binna). Do not edit these
files; if HOT needs a fix, record it here and keep the change minimal.

## Requirements (from upstream)

- x86-64 CPU with AVX2 and BMI2 (Haswell or newer); it uses `_pext_u32`/`_pdep_u32`.
- GCC or Clang on Linux (glibc `__bswap_64`, `posix_memalign`, GNU attributes).
  It does not build with MSVC or on non-x86 targets.
- Keys are C strings of at most 255 bytes including the terminating NUL, so exact
  keys are at most 254 bytes (`lits::max_key_length`).
- Values are 63-bit tuple identifiers; we store pointers to owned key/value entries.

Only `src/hot/hot_trie_hot.cpp` includes these headers, and only that file is
compiled with `-march=${LITS_HOT_ARCH}`. Everything is single-threaded.
