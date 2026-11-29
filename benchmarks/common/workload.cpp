#include "workload.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <numeric>
#include <stdexcept>
#include <string_view>

namespace lits::bench {
namespace {

[[noreturn]] void bad_line(const std::string& path, std::size_t line, const char* why) {
    throw std::runtime_error(path + ":" + std::to_string(line) + ": " + why);
}

void shuffle(std::vector<std::size_t>& items, SplitMix64& rng) {
    // Fisher-Yates from the back.
    for (std::size_t i = items.size(); i > 1; --i) {
        std::swap(items[i - 1], items[rng.below(i)]);
    }
}

} // namespace

std::vector<std::string> load_sorted_keys(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open key file: " + path);
    const std::string bytes{std::istreambuf_iterator<char>(in),
                            std::istreambuf_iterator<char>()};
    if (in.bad()) throw std::runtime_error("cannot read key file: " + path);

    std::vector<std::string> keys;
    std::size_t start = 0;
    std::size_t line = 1;
    while (start < bytes.size()) {
        auto end = bytes.find('\n', start);
        if (end == std::string::npos) end = bytes.size();
        const std::string_view key(bytes.data() + start, end - start);
        if (key.empty()) bad_line(path, line, "empty key");
        for (const char c : key) {
            const auto byte = static_cast<unsigned char>(c);
            if (byte < 1 || byte > 127) bad_line(path, line, "byte outside 1..127");
        }
        if (!keys.empty() && !(std::string_view(keys.back()) < key)) {
            bad_line(path, line, "keys must be sorted by byte value and unique");
        }
        keys.emplace_back(key);
        start = end + 1;
        ++line;
    }
    if (keys.empty()) throw std::runtime_error("key file has no keys: " + path);
    return keys;
}

std::uint64_t SplitMix64::next() {
    std::uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

std::uint64_t SplitMix64::below(std::uint64_t bound) {
    if (bound == 0) throw std::invalid_argument("SplitMix64::below: zero bound");
    // Reject the top partial block so every residue is equally likely.
    const std::uint64_t limit = UINT64_MAX - (UINT64_MAX % bound + 1) % bound;
    std::uint64_t x;
    do {
        x = next();
    } while (x > limit);
    return x % bound;
}

std::vector<std::size_t> uniform_lookup_ranks(std::size_t key_count, std::size_t count,
                                              std::uint64_t seed) {
    if (key_count == 0) throw std::invalid_argument("uniform_lookup_ranks: no keys");
    SplitMix64 rng(seed);
    std::vector<std::size_t> ranks(count);
    for (auto& rank : ranks) rank = static_cast<std::size_t>(rng.below(key_count));
    return ranks;
}

InsertSplit split_for_insert(std::size_t key_count, std::uint64_t seed) {
    std::vector<std::size_t> ranks(key_count);
    std::iota(ranks.begin(), ranks.end(), std::size_t{0});
    SplitMix64 rng(seed);
    shuffle(ranks, rng);
    const std::size_t bulk = key_count - key_count / 2;
    InsertSplit split;
    split.bulkload_ranks.assign(ranks.begin(), ranks.begin() + static_cast<std::ptrdiff_t>(bulk));
    split.insert_ranks.assign(ranks.begin() + static_cast<std::ptrdiff_t>(bulk), ranks.end());
    std::sort(split.bulkload_ranks.begin(), split.bulkload_ranks.end());
    return split;
}

} // namespace lits::bench
