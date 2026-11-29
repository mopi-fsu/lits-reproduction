#pragma once

// Shared benchmark inputs, proposed for all baselines (ART, HOT, SIndex) and
// LITS so that every index sees the same keys and query streams. See
// benchmarks/README.md for the file format and workload definitions.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lits::bench {

// Loads a prepared key file: one key per line ('\n'), sorted by byte value,
// unique, each nonempty with bytes 1..127 except '\n'. A final newline is
// optional. Throws std::runtime_error naming the first bad line.
[[nodiscard]] std::vector<std::string> load_sorted_keys(const std::string& path);

// SplitMix64. Unlike the standard library distributions and std::shuffle, it
// produces identical streams on every compiler and platform.
class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) : state_(seed) {}
    std::uint64_t next();
    // Uniform in [0, bound) without modulo bias; bound must be nonzero.
    std::uint64_t below(std::uint64_t bound);

private:
    std::uint64_t state_;
};

// `count` key ranks drawn uniformly with replacement from [0, key_count).
[[nodiscard]] std::vector<std::size_t> uniform_lookup_ranks(std::size_t key_count,
                                                            std::size_t count,
                                                            std::uint64_t seed);

// Insert workload: a seeded random half of the ranks is bulkloaded (sorted
// ascending), and the other half is inserted afterwards in seeded random order.
// With an odd key count, the bulkload half gets the extra key.
struct InsertSplit {
    std::vector<std::size_t> bulkload_ranks; // Sorted ascending.
    std::vector<std::size_t> insert_ranks;   // Random order.
};
[[nodiscard]] InsertSplit split_for_insert(std::size_t key_count, std::uint64_t seed);

} // namespace lits::bench
