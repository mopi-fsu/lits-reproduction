# Implementation milestones

## 1. Contracts and development setup — all members

- Build the skeleton and review shared interfaces.
- Agree on key ordering, ownership, edge cases, and promotion between node types.
- Create issues for the three modules and assign leads.

## 2. Independent modules

- Opi: common-prefix utilities and GPKL with hand-calculated cases; HPT counts
  and normalized rows; recursive CDF and local prediction; PMSS after calibration.
- Bach: node representation, ownership, sorted bulkload, collision handling,
  lookup, insert, update, delete, and subtree fallback.
- Oyshi: compact leaf operations and scans; dataset loading and deterministic
  generators; baseline adapters and benchmark command-line design.

## 3. First integrated single-threaded index

- Compare index operations and scans against a `std::map` reference.
- Cover misses, duplicates, prefix-related keys, boundaries, and rebuilds.
- Use sanitizers before optimizing memory layouts.

## 4. Evaluation

- Calibrate PMSS on the target hardware using working LIT and HOT implementations.
- Run reproducible point/scan workloads and report memory and bulkload cost.
- Add ablations for HPT, compact leaves, and subtree selection.
- Add concurrency only after single-threaded correctness is established.

The first integrated single-threaded index now supports multi-record bulkload,
lookup, insert, update, erase, ordered scans, promotion, and rebuilding, with
seeded differential checks against `std::map`. It combines HPT/local prediction
and compact leaves. The fallback now uses the authors' single-threaded HOT behind `HotTrie`
when enabled; a portable map backend is available for compatibility only.
Structure selection still uses fixed rules rather than PMSS.

PMSS interpolation and selection are implemented and tested with artificial
calibration tables. Real LIT/HOT calibration and connection to the core remain
pending. The optional ART adapter and runner support synthetic smoke runs and
share deterministic dataset/query preparation code. A reproducible standalone HOT benchmark adapter and SIndex adapter,
the LITS benchmark runner, real dataset experiments, and report results remain
pending. Current example and smoke runs demonstrate functionality, not complete
LITS paper performance.
