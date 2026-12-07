# LITS reproduction — COP5725

An independent course implementation and experimental reproduction of
**LITS: An Optimized Learned Index for Strings** (Yang and Chen, PVLDB 2024).

## Final report and reproducibility publication

The three final nine-page member reports are available in
[paper/final-reports](paper/final-reports/) and the
[final-report release](https://github.com/mopi-fsu/lits-reproduction/releases/tag/cop5725-final-report-2026-12-06).
The supplied PDFs are preserved unchanged and identified by their personal
contribution sections. Earlier editable LaTeX, reusable figures/tables,
and completed experimental evidence remain available; see
[the paper notes](paper/README.txt) for the source-version distinction. The release companion contains frozen
measured code, the four exact prepared 1M-key inputs, full primary and supplemental
results, and SHA-256 manifests. Published paper values, authors-local measurements
and our local reproduction remain explicitly separate.

The repository's root implementation below is an earlier integration base.
Use the release's frozen source and manifests to reproduce the reported results;
root HEAD alone does not identify the measured implementation. Later local
implementation changes have not been folded into this report publication.

**Status: model prediction, initial core, compact leaf, and HOT subtrie implemented.** Prefix
length, GPKL, local GPKL, HPT training/string-CDF prediction, local linear prediction,
core ownership/validation, routing helpers, empty/single-record index operations,
and compact-leaf insert/lookup/scan have correctness tests. The compact leaf uses
the paper's layout: 64-bit h-pointers (16-bit hash, 48-bit kv-entry pointer) with
hash-filtered search. Multi-record index
operations remain placeholders that throw `std::logic_error`. PMSS validates
caller-supplied calibration and implements interpolation/selection, but real
benchmark calibration is not yet available.
There are no performance results yet. The benchmark entry point exits with an
explicit not-implemented message.

## Team and ownership

| Lead | Module | Main paths |
| --- | --- | --- |
| Md Mehrab Hossain Opi ([@mopi-fsu](https://github.com/mopi-fsu)) | HPT, CDF prediction, local models, GPKL, PMSS | `include/lits/model/`, `src/model/` |
| Bach Nguyen ([@bach6104](https://github.com/bach6104)) | Core nodes, collisions, subtree integration, index operations | `include/lits/core/`, `src/core/` |
| Taskia Taher Oyshi ([@taskia15](https://github.com/taskia15)) | Compact leaves, scans, datasets, baselines, evaluation | `include/lits/leaf/`, `src/leaf/`, `benchmarks/`, `scripts/` |

All members share integration, correctness validation, and the final report.

## Start here

Accept your collaborator invitation, clone this repository, and read your starter
issue for exact files, deliverables, dependencies, and completion checks:

- [Bach: core node ownership and bulkload validation (#1)](https://github.com/mopi-fsu/lits-reproduction/issues/1)
- [Oyshi: compact-leaf insert, lookup, and ordered scan (#2)](https://github.com/mopi-fsu/lits-reproduction/issues/2)
- [Opi: common-prefix utilities and GPKL (#3)](https://github.com/mopi-fsu/lits-reproduction/issues/3)

Read [the interface contract](docs/interfaces.md) and
[contribution workflow](CONTRIBUTING.md), create a feature branch, and open a pull
request referencing your issue. Changes to shared interfaces need agreement
from the affected module leads.

## Build

Requirements: a C++17 compiler, CMake 3.16+, and a build tool such as Make.
On Ubuntu/Debian: `sudo apt install build-essential cmake`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 2
./build/lits_example
ctest --test-dir build --output-on-failure
```

**HOT subtries.** The authors' single-threaded HOT is vendored in `third_party/hot/`.
On Linux x86-64 with GCC/Clang it is used by default and needs a CPU with AVX2 and
BMI2 (Haswell or newer); only `src/hot/hot_trie_hot.cpp` is compiled with
`-march=${LITS_HOT_ARCH}` (default `haswell`). On other platforms, or with
`-DLITS_USE_HOT=OFF`, a portable `std::map` stand-in is built instead, and its
timings must not be reported as HOT/LITS results. Keys are limited to 254 bytes.

Use a separate `build-release` directory and `-DCMAKE_BUILD_TYPE=Release` for
future benchmarks. GitHub Actions builds both configurations, runs the GPKL,
HPT training/prediction, local model, PMSS, compact leaf, core, and routing tests, and
runs the scaffold executable.
Multi-record index integration is not implemented or covered yet.

## Baselines

The ART baseline (upstream libart, issue #12) builds with `-DLITS_WITH_ART=ON`
and has been run on synthetic keys only, not yet on the paper's datasets; see
[benchmarks/adapters/art](benchmarks/adapters/art/README.md) and
[benchmarks/README.md](benchmarks/README.md) for the shared input format.

## Layout

```text
include/lits/       Shared types and module contracts
src/model/         Opi's implementation
src/core/          Bach's implementation
src/leaf/          Oyshi's implementation
examples/          Small usage examples
benchmarks/        Workload runner and future baseline adapters
tests/             Correctness-test plan; add tests as algorithms land
scripts/           Future dataset preparation and plotting tools
data/              Local raw and processed data (ignored by Git)
docs/              Interfaces, milestones, and research references
.github/           CI and pull request template
```

Read [the interface contract](docs/interfaces.md), [milestones](docs/milestones.md),
and [contribution workflow](CONTRIBUTING.md) before starting implementation.

## Research sources

- [Paper](https://www.vldb.org/pvldb/vol17/p3415-chen.pdf)
- [Authors' original implementation](https://github.com/schencoding/lits/tree/master/LITS)

This repository starts with newly written scaffolding. Upstream source and the
paper are not vendored. See [research notes](docs/references.md) before importing
third-party code. LITS+ is outside the initial reproduction scope.
