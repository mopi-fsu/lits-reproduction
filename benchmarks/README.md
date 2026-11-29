# Benchmarks

Owner: Oyshi. `main.cpp` is still the placeholder LITS benchmark entry point (it
exits without measuring). Baselines live under `adapters/<baseline>/`:

- [`adapters/art/`](adapters/art/README.md): ART via upstream libart (issue #12),
  built with `-DLITS_WITH_ART=ON`.

## Shared inputs (proposal for HOT, SIndex, and LITS)

`common/workload.hpp` is proposed as the one input convention for every index,
so all of them see the same keys and query streams. Opi (HOT) and Bach (SIndex):
please review before building on it; changes are welcome but should be agreed
here first.

**Key files.** One key per line, separated by `\n`, sorted by unsigned byte
value, unique, each nonempty with bytes 1..127 (so `\n` cannot occur inside a
key). `load_sorted_keys` rejects anything else with the line number.
`scripts/prepare_keys.py` produces this format from a raw file, drops keys it
cannot represent (counted, never altered), and writes a `.json` sidecar with
counts and SHA-256 hashes. Datasets stay out of Git under `data/`.

**Values.** Key `i` in sorted order has value `i`.

**Query streams.** `SplitMix64` with explicit bias-free bounding and our own
Fisher-Yates shuffle. Standard-library distributions and `std::shuffle` differ
between libstdc++ and libc++, so they are not used. Tests pin the outputs to an
independent Python implementation.

- Lookup: `uniform_lookup_ranks(keys, count, seed)`, uniform with replacement.
- Insert: `split_for_insert(keys, seed)` bulkloads a random half (sorted; the
  extra key goes there for odd counts) and inserts the rest in random order.

**Still to agree as a team:** which real datasets and sizes (address, dblp, url,
wiki, ...) and their preprocessing, the benchmark machine, the memory method
(tree walk vs. RSS), and whether to add Zipfian lookups or YCSB mixes.
