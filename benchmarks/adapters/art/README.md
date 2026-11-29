# ART baseline (libart)

Owner: Oyshi. Issue #12. This directory wraps upstream
[libart](https://github.com/armon/libart) for our benchmarks. The ART itself is
upstream code; we only add the adapter, the runner, and scripts.

## Upstream

| | |
| --- | --- |
| Repository | https://github.com/armon/libart |
| Pinned commit | `301046804af165269e37da6725f5a4aec9ecc881` (2021-02-11, latest on `master`) |
| License | BSD 3-Clause (`LICENSE` in the upstream repo, Copyright (c) 2012 Armon Dadgar). GitHub's API labels it `NOASSERTION`; the text is the standard 3-clause form. |
| Language | C99, one file (`src/art.c`, `src/art.h`) |
| Runtime dependencies | None (libc only) |
| Test dependency | [Check](https://libcheck.github.io/check/) (only for upstream's own tests) |

libart is not copied into this repository. CMake downloads the pinned commit at
configure time with `FetchContent` and compiles `src/art.c` as C99.

## Build and check

```sh
cmake -S . -B build-art-release -DCMAKE_BUILD_TYPE=Release -DLITS_WITH_ART=ON
cmake --build build-art-release --parallel 4
ctest --test-dir build-art-release --output-on-failure   # includes art_adapter
```

`LITS_WITH_ART` is off by default, so the normal build never needs the network.
Offline (for example on a server without GitHub access), clone libart, check out
the pinned commit, and add `-DFETCHCONTENT_SOURCE_DIR_LIBART=/path/to/libart`.

Upstream's own tests (11 checks) run with `scripts/art_upstream_tests.sh`, which
needs libcheck (`brew install check` or `apt install check`).

## Adapter contract (`art_index.hpp`)

- **Keys.** The project's keys: nonempty, bytes 1..127. libart cannot store a
  key that is a prefix of another stored key unless keys are terminated, so the
  adapter passes each key *with* its trailing NUL (`std::string::c_str()`,
  length `size() + 1`), as upstream's tests do. Because NUL sorts below every
  supported byte, libart's order equals our byte order (tested with `a`, `ab`,
  `abc`, ...). The NUL costs one byte per key, reported as `terminator_bytes`.
- **Values.** libart stores one `void*` per key and returns `NULL` for a miss.
  The adapter stores `value + 1` directly in that pointer (no extra allocation,
  so no extra memory), keeping value 0 distinct from a miss. Values
  `0..UINT64_MAX-1` are supported; `UINT64_MAX` throws `std::invalid_argument`.
  Requires 64-bit pointers (checked by `static_assert`).
- **Duplicates.** `insert` uses `art_insert_no_replace`: an existing key returns
  `false` and keeps its old value.
- **Ownership.** libart copies key bytes into its leaves; the caller's string is
  not kept. The adapter owns the tree and frees it in its destructor.
- **Bulkload.** libart has no bulk build. `bulkload` validates sorted unique
  records, then inserts them one by one in sorted order.
- **Key length.** Up to `INT_MAX - 1` bytes, because libart takes the length
  (including the NUL) as an `int`.
- **Short missing keys (upstream bug).** libart checks at most 10 bytes of a
  node's compressed prefix (`MAX_PREFIX_LEN`) and then jumps ahead, so
  `art_search` can read past the end of a missing key that is shorter than a
  stored prefix ([armon/libart#42](https://github.com/armon/libart/issues/42),
  open; confirmed here with AddressSanitizer). The answer is still correct,
  because the final leaf comparison checks the full key. We do not patch
  libart. Instead, `lookup` copies such a key into a NUL-padded buffer as long
  as the longest stored key, which keeps every read in bounds. The upstream bugs
  about keys that are prefixes of other keys (#17, #51, #54) do not apply,
  because every key ends in NUL and no key contains NUL.
- **Unchecked paths.** `insert_unchecked` / `lookup_unchecked` skip the
  per-call key scan and the padding. The runner uses them inside timed loops:
  the key file was validated when it was loaded, and the benchmark looks up
  only stored keys, which cannot trigger the over-read (a stored key's path
  never goes deeper than its own length). Inserts also track the longest key,
  one comparison per insert.

Not supported yet: range scans (libart offers only full and prefix iteration
through callbacks; a lower-bound scan would need an extension, documented
separately if added), deletion in the benchmark, and concurrency.

## Workloads and timing boundaries

The runner (`lits_art_bench`) reads a prepared key file (see
`benchmarks/README.md`). Key `i` in sorted order gets value `i`. Each trial
builds a fresh index.

| Workload | Untimed setup | Timed region | `ops` |
| --- | --- | --- | --- |
| `bulkload` | none | insert all keys in sorted order into an empty index | all keys |
| `lookup` | bulkload all keys | `--lookups` lookups of existing keys drawn uniformly with replacement (seeded) | lookups |
| `insert` | bulkload a seeded random half (sorted) | insert the other half in seeded random order | inserted keys |

Not timed: reading and validating the key file, generating query streams, and
the correctness check after each trial (every key must map to its value; a
failure aborts the run, so no row is written for a wrong result). Timing uses
`std::chrono::steady_clock`. The lookup `checksum` (sum of returned values)
keeps the compiler from removing the loop.

## Memory

`ArtIndex::memory()` walks the tree and adds up the bytes libart requested from
`calloc`: `sizeof` each Node4/16/48/256, and `sizeof(art_leaf)` plus key length
per leaf. Allocator rounding and malloc bookkeeping are **not** included. CSV
columns, all in bytes after the workload:

- `inner_node_bytes`: inner nodes.
- `leaf_header_bytes`: 16 bytes per leaf (the value pointer, the key length, padding).
- `terminator_bytes`: 1 per key (the NUL).
- `structure_bytes`: everything except original key bytes
  (`tree header + inner + leaf header + terminator`). This is the index overhead.
- `key_bytes`: the original key bytes copied into leaves, reported separately.

## CSV columns

`index, index_commit, lits_commit, dataset, dataset_keys, workload, seed, trial,
ops, seconds, mops_per_sec, stored_keys, structure_bytes, inner_node_bytes,
leaf_header_bytes, terminator_bytes, key_bytes, checksum, compiler, build_type,
machine`. `lits_commit` ends in `-dirty` when the working tree had uncommitted
changes.

## Running

```sh
python3 scripts/gen_synthetic_keys.py --kind url --count 1000000 --seed 42 data/raw/synthetic-url.txt
python3 scripts/prepare_keys.py data/raw/synthetic-url.txt data/processed/synthetic-url.keys
scripts/run_art_baseline.sh output/art.csv data/processed/synthetic-url.keys
```

`TRIALS`, `LOOKUPS`, `SEED`, `BUILD_DIR`, and `LIBART_DIR` override the defaults
(3, 1000000, 42, `build-art-release`, download).

## Sample output

`sample/art-synthetic-m5.csv` is one run of the commands above, on synthetic
data only, on a MacBook (Apple M5, macOS 26, Apple clang 21, Release, single
thread) with other applications open. It shows the format and is a smoke test.
It is **not** a result for the paper's datasets and must not be compared with
LITS or other baselines until the shared datasets, machine, and settings are
agreed. The rows say `a8442ac-dirty` because the run was made from this branch
before it was committed.

| Dataset (synthetic) | Keys | Avg key length | Bulkload Mops/s | Lookup Mops/s | Insert Mops/s | Structure bytes/key |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `url` | 997,392 | 45.3 | 8.40 | 5.62 | 3.19 | 42.3 |
| `rands` | 1,000,000 | 20.0 | 20.62 | 10.13 | 5.65 | 48.9 |

Throughputs are medians of 3 trials (the CSV has every trial). The laptop is
noisy: one `rands` bulkload trial ran at 16.4 Mops/s, and an earlier run of
nearly the same code gave `rands` medians about 10% higher. Treat differences of
that size as noise until runs are repeated on a quiet, dedicated machine.

## Known limitations

- libart does not check `calloc` results, so running out of memory crashes
  instead of reporting an error.
- libart's insert recurses once per tree level, so stack use grows with key
  length; this is fine for the target datasets.
- Memory excludes allocator overhead; an RSS-based measurement would include it
  but is noisier. Agree on one method with the other baselines before comparing.
