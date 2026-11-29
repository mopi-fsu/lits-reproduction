// Correctness checks for the libart adapter (benchmarks/adapters/art) and the
// shared benchmark inputs (benchmarks/common). Built only with -DLITS_WITH_ART=ON.

#include "adapters/art/art_index.hpp"
#include "common/workload.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using lits::Record;
using lits::Value;
using lits::bench::ArtIndex;

namespace {

int failures = 0;

#define CHECK(condition)                                                           \
    do {                                                                           \
        if (!(condition)) {                                                        \
            std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK failed: "          \
                      << #condition << '\n';                                       \
            ++failures;                                                            \
        }                                                                          \
    } while (false)

template <typename F>
bool throws_invalid(F&& action) {
    try {
        action();
    } catch (const std::invalid_argument&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

template <typename F>
bool throws_runtime(F&& action) {
    try {
        action();
    } catch (const std::runtime_error&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

void test_empty_index() {
    ArtIndex index;
    CHECK(index.size() == 0);
    CHECK(!index.lookup("a"));
    CHECK(index.ordered_records().empty());
    CHECK(index.memory().leaves == 0);
    CHECK(index.memory().inner_node_bytes == 0);
}

void test_values_and_duplicates() {
    ArtIndex index;
    CHECK(index.insert("zero", 0));
    CHECK(index.insert("max", ArtIndex::max_value));
    CHECK(index.lookup("zero") == std::optional<Value>(0));
    CHECK(index.lookup("max") == std::optional<Value>(ArtIndex::max_value));
    CHECK(!index.insert("zero", 7));                 // Duplicate rejected...
    CHECK(index.lookup("zero") == std::optional<Value>(0)); // ...and unchanged.
    CHECK(index.size() == 2);
    CHECK(throws_invalid([&] { static_cast<void>(index.insert("big", UINT64_MAX)); }));
    CHECK(!index.lookup("big"));
    CHECK(index.size() == 2);
}

// Without the NUL terminator, libart cannot store a key that prefixes another.
void test_prefix_related_keys() {
    ArtIndex index;
    const std::vector<std::string> keys = {"a", "ab", "abc", "abcd", "abd", "b", "ba"};
    // Insert longest first and shortest first to cover both leaf splits.
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        CHECK(index.insert(*it, it->size()));
    }
    for (const auto& key : keys) CHECK(index.lookup(key) == std::optional<Value>(key.size()));
    CHECK(!index.lookup("abcde"));
    CHECK(!index.lookup("aa"));
    CHECK(!index.lookup("c"));
    const auto records = index.ordered_records();
    CHECK(records.size() == keys.size());
    for (std::size_t i = 0; i < records.size() && i < keys.size(); ++i) {
        CHECK(records[i].key == keys[i]);
    }
}

void test_byte_boundaries() {
    ArtIndex index;
    const std::string low(1, '\x01');
    const std::string high(1, '\x7f');
    CHECK(index.insert(high, 2));
    CHECK(index.insert(low, 1));
    CHECK(index.insert(low + high, 3));
    CHECK(index.lookup(low) == std::optional<Value>(1));
    CHECK(index.lookup(high) == std::optional<Value>(2));
    const auto records = index.ordered_records();
    CHECK(records.size() == 3);
    if (records.size() == 3) {
        CHECK(records[0].key == low);
        CHECK(records[1].key == low + high);
        CHECK(records[2].key == high);
    }
}

void test_unsupported_keys() {
    ArtIndex index;
    CHECK(index.insert("k", 1));
    const std::vector<std::string> bad = {"", std::string("a\0b", 3), std::string(1, '\0'),
                                          "\x80", "a\xff"};
    for (const auto& key : bad) {
        CHECK(throws_invalid([&] { static_cast<void>(index.insert(key, 1)); }));
        CHECK(throws_invalid([&] { static_cast<void>(index.lookup(key)); }));
    }
    CHECK(index.size() == 1);
    CHECK(!lits::bench::is_supported_key(""));
    CHECK(lits::bench::is_supported_key("ok"));
}

void test_key_ownership() {
    ArtIndex index;
    {
        std::string key = "temporary";
        CHECK(index.insert(key, 5));
        key.assign("overwritten");
    }
    CHECK(index.lookup("temporary") == std::optional<Value>(5));
    CHECK(!index.lookup("overwritten"));
}

void test_bulkload_validation() {
    ArtIndex index;
    CHECK(throws_invalid([&] { index.bulkload({{"b", 1}, {"a", 2}}); }));
    CHECK(throws_invalid([&] { index.bulkload({{"a", 1}, {"a", 2}}); }));
    CHECK(throws_invalid([&] { index.bulkload({{"a", 1}, {"", 2}}); }));
    CHECK(throws_invalid([&] { index.bulkload({{"a", UINT64_MAX}}); }));
    CHECK(index.size() == 0); // Rejected input changes nothing.
    index.bulkload({{"a", 1}, {"b", 2}});
    CHECK(index.size() == 2);
    CHECK(throws_invalid([&] { index.bulkload({{"c", 3}}); })); // Not empty.
    CHECK(index.size() == 2);
}

void test_memory_accounting() {
    ArtIndex index;
    index.bulkload({{"apple", 1}, {"apply", 2}, {"banana", 3}});
    const auto memory = index.memory();
    CHECK(memory.leaves == 3);
    CHECK(memory.key_bytes == 5 + 5 + 6);
    CHECK(memory.terminator_bytes == 3);
    CHECK(memory.inner_nodes >= 1);
    CHECK(memory.inner_node_bytes > 0);
    CHECK(memory.structure_bytes() == memory.tree_header_bytes + memory.inner_node_bytes +
                                          memory.leaf_header_bytes + memory.terminator_bytes);
}

// Fan-outs that end in a Node4, Node16, Node48, and Node256 under one prefix.
void test_memory_per_node_type() {
    for (const int fanout : {3, 10, 40, 100}) {
        ArtIndex index;
        for (int byte = 1; byte <= fanout; ++byte) {
            CHECK(index.insert("q" + std::string(1, static_cast<char>(byte)), 1));
        }
        const auto memory = index.memory();
        CHECK(memory.leaves == static_cast<std::size_t>(fanout));
        CHECK(memory.key_bytes == static_cast<std::size_t>(2 * fanout));
        CHECK(memory.inner_nodes == 1);
    }
}

// Grows nodes through Node4 -> 16 -> 48 -> 256 and checks every key and order.
void test_node_growth() {
    ArtIndex index;
    std::map<std::string, Value> reference;
    for (int byte = 1; byte <= 127; ++byte) {
        const std::string key = "p" + std::string(1, static_cast<char>(byte));
        CHECK(index.insert(key, static_cast<Value>(byte)));
        reference.emplace(key, static_cast<Value>(byte));
    }
    CHECK(index.size() == reference.size());
    const auto records = index.ordered_records();
    CHECK(records.size() == reference.size());
    auto it = reference.begin();
    for (std::size_t i = 0; i < records.size() && it != reference.end(); ++i, ++it) {
        CHECK(records[i].key == it->first);
        CHECK(records[i].value == it->second);
    }
    CHECK(index.memory().leaves == reference.size());
}

// Seeded differential check against std::map over prefix-heavy random keys.
void test_against_map() {
    std::mt19937 rng(0x41525421);
    const std::string alphabet = "aAbz\x01\x7f";
    auto random_key = [&] {
        std::string key(1 + rng() % 6, 'a');
        for (auto& c : key) c = alphabet[rng() % alphabet.size()];
        return key;
    };
    for (int round = 0; round < 300; ++round) {
        ArtIndex index;
        std::map<std::string, Value> reference;
        std::vector<Record> initial;
        const int initial_count = static_cast<int>(rng() % 40);
        for (int i = 0; i < initial_count; ++i) reference.emplace(random_key(), rng());
        for (const auto& [key, value] : reference) initial.push_back(Record{key, value});
        index.bulkload(initial);
        for (int step = 0; step < 200; ++step) {
            const std::string key = random_key();
            if (rng() % 2 == 0) {
                const Value value = rng();
                CHECK(index.insert(key, value) == reference.emplace(key, value).second);
            } else {
                const auto found = reference.find(key);
                const auto got = index.lookup(key);
                CHECK(got.has_value() == (found != reference.end()));
                if (got && found != reference.end()) CHECK(*got == found->second);
            }
        }
        CHECK(index.size() == reference.size());
        const auto records = index.ordered_records();
        CHECK(records.size() == reference.size());
        auto it = reference.begin();
        for (std::size_t i = 0; i < records.size() && it != reference.end(); ++i, ++it) {
            CHECK(records[i].key == it->first && records[i].value == it->second);
        }
        CHECK(index.memory().leaves == reference.size());
    }
}

// libart compresses at most 10 prefix bytes per node (MAX_PREFIX_LEN); longer
// shared prefixes take its optimistic path. Under AddressSanitizer this also
// checks that short missing keys do not read out of bounds (libart issue #42).
void test_long_shared_prefixes() {
    ArtIndex index;
    const std::string prefix(30, 'a');
    CHECK(index.insert(prefix + "X", 1));
    CHECK(index.insert(prefix + "Y", 2));
    for (std::size_t length = 1; length <= prefix.size() + 2; ++length) {
        std::string probe(length, 'a');
        if (length == prefix.size() + 1) probe.back() = 'Z';
        probe.shrink_to_fit(); // Keep the heap buffer tight so ASan sees over-reads.
        CHECK(!index.lookup(probe));
    }
    CHECK(index.lookup(prefix + "X") == std::optional<Value>(1));
    CHECK(!index.lookup(prefix.substr(0, 20) + "b" + prefix.substr(21) + "X"));

    std::mt19937 rng(0x4c4f4e47);
    const std::vector<std::string> stems = {std::string(25, 'p'), "https://www.example.com/",
                                            "https://www.example.org/a/", "q"};
    auto random_key = [&] {
        std::string key = stems[rng() % stems.size()];
        if (rng() % 4 == 0) key.resize(1 + rng() % key.size()); // Cut inside a prefix.
        const std::size_t extra = rng() % 20;
        for (std::size_t i = 0; i < extra; ++i) key += "ab/\x01\x7f"[rng() % 5];
        return key;
    };
    for (int round = 0; round < 100; ++round) {
        ArtIndex tree;
        std::map<std::string, Value> reference;
        for (int step = 0; step < 300; ++step) {
            const std::string key = random_key();
            if (rng() % 2 == 0) {
                const Value value = rng();
                CHECK(tree.insert(key, value) == reference.emplace(key, value).second);
            } else {
                const auto found = reference.find(key);
                const auto got = tree.lookup(key);
                CHECK(got.has_value() == (found != reference.end()));
                if (got && found != reference.end()) CHECK(*got == found->second);
            }
        }
        const auto records = tree.ordered_records();
        CHECK(records.size() == reference.size());
        auto it = reference.begin();
        for (std::size_t i = 0; i < records.size() && it != reference.end(); ++i, ++it) {
            CHECK(records[i].key == it->first && records[i].value == it->second);
        }
        std::size_t key_bytes = 0;
        for (const auto& entry : reference) key_bytes += entry.first.size();
        CHECK(tree.memory().key_bytes == key_bytes);
    }
}

std::string write_temp(const std::string& name, const std::string& contents) {
    const std::string path = std::string(LITS_TEST_TMP_DIR) + "/" + name;
    std::ofstream(path, std::ios::binary) << contents;
    return path;
}

void test_key_file_loader() {
    using lits::bench::load_sorted_keys;
    CHECK(load_sorted_keys(write_temp("ok.txt", "a\nab\nb\n")) ==
          std::vector<std::string>({"a", "ab", "b"}));
    CHECK(load_sorted_keys(write_temp("no_final_newline.txt", "a\nb")) ==
          std::vector<std::string>({"a", "b"}));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("unsorted.txt", "b\na\n"))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("dup.txt", "a\na\n"))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("blank.txt", "a\n\nb\n"))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("blank_first.txt", "\na\n"))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("high.txt", "a\n\x80\n"))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("nul.txt", std::string("a\nb\0c\n", 6)))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(write_temp("empty.txt", ""))); }));
    CHECK(throws_runtime([&] { static_cast<void>(load_sorted_keys(std::string(LITS_TEST_TMP_DIR) + "/missing")); }));
}

void test_workload_streams() {
    using namespace lits::bench;
    // Fixed reference outputs: the streams must not change between platforms,
    // or the baselines would see different queries.
    SplitMix64 rng(42);
    CHECK(rng.next() == 0xbdd732262feb6e95ULL);
    CHECK(rng.next() == 0x28efe333b266f103ULL);

    // Expected values come from an independent Python implementation.
    CHECK(uniform_lookup_ranks(10, 8, 7) ==
          std::vector<std::size_t>({7, 4, 6, 3, 4, 5, 8, 2}));
    const auto eight = split_for_insert(8, 3);
    CHECK(eight.bulkload_ranks == std::vector<std::size_t>({0, 1, 4, 7}));
    CHECK(eight.insert_ranks == std::vector<std::size_t>({2, 6, 3, 5}));

    const auto ranks = uniform_lookup_ranks(10, 1000, 7);
    CHECK(ranks.size() == 1000);
    CHECK(std::all_of(ranks.begin(), ranks.end(), [](std::size_t r) { return r < 10; }));
    CHECK(ranks == uniform_lookup_ranks(10, 1000, 7));
    CHECK(ranks != uniform_lookup_ranks(10, 1000, 8));
    CHECK(throws_invalid([] { static_cast<void>(uniform_lookup_ranks(0, 1, 1)); }));

    for (const std::size_t n : {0, 1, 2, 7, 1000}) {
        const auto split = split_for_insert(n, 3);
        CHECK(split.bulkload_ranks.size() == n - n / 2);
        CHECK(split.insert_ranks.size() == n / 2);
        CHECK(std::is_sorted(split.bulkload_ranks.begin(), split.bulkload_ranks.end()));
        std::vector<std::size_t> all = split.bulkload_ranks;
        all.insert(all.end(), split.insert_ranks.begin(), split.insert_ranks.end());
        std::sort(all.begin(), all.end());
        bool permutation = all.size() == n;
        for (std::size_t i = 0; permutation && i < n; ++i) permutation = all[i] == i;
        CHECK(permutation);
    }
    const auto a = split_for_insert(1000, 3);
    CHECK(a.insert_ranks == split_for_insert(1000, 3).insert_ranks);
    CHECK(!std::is_sorted(a.insert_ranks.begin(), a.insert_ranks.end()));
}

} // namespace

int main() {
    test_empty_index();
    test_values_and_duplicates();
    test_prefix_related_keys();
    test_byte_boundaries();
    test_unsupported_keys();
    test_key_ownership();
    test_bulkload_validation();
    test_memory_accounting();
    test_memory_per_node_type();
    test_node_growth();
    test_against_map();
    test_long_shared_prefixes();
    test_key_file_loader();
    test_workload_streams();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "art adapter tests passed\n";
    return EXIT_SUCCESS;
}
