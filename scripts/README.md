# Data and plotting scripts

Owner: Oyshi. Add deterministic dataset preprocessing, synthetic generation,
and plotting scripts here. Record source URLs, preprocessing steps, and seeds.
Never commit downloaded datasets or generated benchmark output.

| Script | Purpose |
| --- | --- |
| `prepare_keys.py` | Raw one-key-per-line file to the shared sorted, unique key format (`benchmarks/README.md`), with a `.json` sidecar of counts and hashes. |
| `gen_synthetic_keys.py` | Seeded synthetic `rands` or URL-shaped keys for smoke tests. Not the paper's datasets. |
| `run_art_baseline.sh` | Builds the ART baseline in Release, runs its correctness tests, then benchmarks key files into a CSV. |
| `art_upstream_tests.sh` | Builds and runs libart's own test suite at the pinned commit (needs libcheck). |
