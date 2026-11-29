// Differential tests for lits::HotTrie (the HOT subtrie container) against std::map,
// which is used purely as a REFERENCE. Runs against whichever backend was built
// (real HOT with LITS_USE_HOT=ON, the portable stand-in otherwise).
// Optional argv[1]: added to every seed, to sweep different random sequences.
#include "lits/hot/hot_trie.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

static int failures = 0;
static std::uint64_t g_seed_offset = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ++failures;                                                          \
            std::cerr << __FILE__ << ":" << __LINE__ << " CHECK failed: " #cond  \
                      << "\n";                                                   \
        }                                                                        \
    } while (0)

template <class Ex, class F>
static bool throws(F&& f) {
    try {
        f();
    } catch (const Ex&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

#define CHECK_THROWS(expr) CHECK(throws<std::invalid_argument>([&] { (void)(expr); }))

using lits::HotTrie;
using lits::Record;
using lits::Value;
using Ref = std::map<std::string, Value>;

static std::string random_key(std::mt19937_64& rng, std::size_t alphabet, std::size_t max_len) {
    const std::size_t len = 1 + rng() % max_len;
    std::string key;
    for (std::size_t i = 0; i < len; ++i) key.push_back(static_cast<char>('a' + rng() % alphabet));
    return key;
}

static std::vector<Record> scan(const HotTrie& t, const std::string& lower, std::size_t limit) {
    std::vector<Record> out;
    t.scan(lower, limit, out);
    return out;
}

static std::vector<Record> expect_scan(const Ref& ref, const std::string& lower, std::size_t limit) {
    std::vector<Record> out;
    for (auto it = lower.empty() ? ref.begin() : ref.lower_bound(lower);
         it != ref.end() && out.size() < limit; ++it) {
        out.push_back(Record{it->first, it->second});
    }
    return out;
}

static bool same(const std::vector<Record>& a, const std::vector<Record>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].key != b[i].key || a[i].value != b[i].value) return false;
    }
    return true;
}

static bool matches(const HotTrie& t, const Ref& ref, std::mt19937_64& rng, std::size_t alphabet,
                    std::size_t max_len) {
    if (t.size() != ref.size()) {
        std::cerr << "  size " << t.size() << " != " << ref.size() << '\n';
        return false;
    }
    for (const auto& [k, v] : ref) {
        const auto got = t.lookup(k);
        if (!got || *got != v) {
            std::cerr << "  lookup mismatch for key of length " << k.size() << '\n';
            return false;
        }
    }
    for (int i = 0; i < 50; ++i) { // misses must stay misses
        const std::string probe = random_key(rng, alphabet, max_len);
        if (t.lookup(probe).has_value() != (ref.count(probe) == 1)) {
            std::cerr << "  probe mismatch: " << probe << '\n';
            return false;
        }
    }
    if (!same(scan(t, "", ref.size() + 5), expect_scan(ref, "", ref.size() + 5))) {
        std::cerr << "  full scan mismatch\n";
        return false;
    }
    // Bounded scans: from a stored key, from just above it, from random probes.
    std::vector<std::string> bounds;
    for (int i = 0; i < 40; ++i) bounds.push_back(random_key(rng, alphabet, max_len));
    if (!ref.empty()) {
        auto it = ref.begin();
        std::advance(it, static_cast<std::ptrdiff_t>(rng() % ref.size()));
        bounds.push_back(it->first);
        if (it->first.size() < lits::max_key_length) bounds.push_back(it->first + '\x01');
    }
    for (const auto& bound : bounds) {
        for (std::size_t limit : {std::size_t{0}, std::size_t{1}, std::size_t{7}, ref.size() + 3}) {
            if (!same(scan(t, bound, limit), expect_scan(ref, bound, limit))) {
                std::cerr << "  scan mismatch from bound of length " << bound.size() << " limit "
                          << limit << '\n';
                return false;
            }
        }
    }
    return true;
}

// scan() appends to `out` rather than replacing it.
static void test_scan_appends() {
    HotTrie t;
    CHECK(t.insert("a", 1));
    CHECK(t.insert("b", 2));
    std::vector<Record> out{Record{"keep", 9}};
    t.scan("", 10, out);
    CHECK(out.size() == 3);
    CHECK(out[0].key == "keep");
    CHECK(out[1].key == "a" && out[2].key == "b");
}

// Zero, one and two entries are special cases inside HOT (root is empty / a leaf / a
// two-entry node), so cover them explicitly, including scan bounds around each key.
static void test_tiny() {
    HotTrie t;
    CHECK(t.size() == 0);
    CHECK(!t.lookup("a").has_value());
    CHECK(!t.update("a", 1));
    CHECK(!t.erase("a"));
    CHECK(scan(t, "", 5).empty());
    CHECK(scan(t, "m", 5).empty());

    CHECK(t.insert("m", 10));
    CHECK(!t.insert("m", 11)); // duplicate: unchanged
    CHECK(t.lookup("m") == std::optional<Value>(10));
    CHECK(t.size() == 1);
    CHECK(scan(t, "", 5).size() == 1);
    CHECK(scan(t, "a", 5).size() == 1); // bound below the only key
    CHECK(scan(t, "m", 5).size() == 1); // bound equal to it
    CHECK(scan(t, "n", 5).empty());     // bound above it
    CHECK(scan(t, "a", 0).empty());

    CHECK(t.update("m", 12));
    CHECK(t.lookup("m") == std::optional<Value>(12));

    CHECK(t.insert("ma", 20)); // "m" is a prefix of "ma"
    CHECK(t.insert("a", 30));
    const Ref ref{{"a", 30}, {"m", 12}, {"ma", 20}};
    for (const char* bound : {"", "a", "b", "m", "ma", "mb", "z"}) {
        CHECK(same(scan(t, bound, 10), expect_scan(ref, bound, 10)));
    }

    CHECK(t.erase("ma"));
    CHECK(t.erase("a"));
    CHECK(t.erase("m"));
    CHECK(t.size() == 0);
    CHECK(!t.erase("m"));
    CHECK(scan(t, "", 5).empty());
    CHECK(t.insert("m", 1)); // reusable after becoming empty
    CHECK(t.lookup("m") == std::optional<Value>(1));
}

static void test_unsupported_keys() {
    HotTrie t;
    CHECK(t.insert("a", 1));
    const std::string longest(lits::max_key_length, 'x');
    const std::string too_long(lits::max_key_length + 1, 'x');
    const std::string with_nul("a\0b", 3);
    CHECK_THROWS(t.insert("", 1));
    CHECK_THROWS(t.lookup(""));
    CHECK_THROWS(t.update("", 1));
    CHECK_THROWS(t.erase(""));
    CHECK_THROWS(t.insert(too_long, 1));
    CHECK_THROWS(t.lookup(too_long));
    CHECK_THROWS(t.update(too_long, 1));
    CHECK_THROWS(t.erase(too_long));
    CHECK_THROWS(t.insert(with_nul, 1));
    CHECK_THROWS(t.lookup(with_nul));
    CHECK_THROWS(scan(t, too_long, 5));
    CHECK_THROWS(scan(t, with_nul, 5));
    CHECK(t.size() == 1); // rejected input changed nothing

    // The longest accepted key is distinguishable from its own prefix and neighbors.
    CHECK(t.insert(longest, 7));
    CHECK(t.insert(longest.substr(1), 8));
    CHECK(t.lookup(longest) == std::optional<Value>(7));
    CHECK(t.lookup(longest.substr(1)) == std::optional<Value>(8));
    CHECK(!t.lookup(longest.substr(2)).has_value());
}

// Keys that differ only deep into the string, and a chain of prefixes a, aa, aaa, ...
static void test_long_and_prefix_keys() {
    Ref ref;
    HotTrie t;
    for (std::size_t len = 1; len <= lits::max_key_length; ++len) {
        const std::string key(len, 'a');
        CHECK(t.insert(key, len));
        ref.emplace(key, len);
    }
    for (char c = 'a'; c <= 'z'; ++c) {
        const std::string key = std::string(lits::max_key_length - 1, 'b') + c;
        CHECK(t.insert(key, static_cast<Value>(c)));
        ref.emplace(key, static_cast<Value>(c));
    }
    std::mt19937_64 rng(77 + g_seed_offset);
    CHECK(matches(t, ref, rng, 2, 40));
    // Erase the chain from the long end; every step must keep the rest intact.
    for (std::size_t len = lits::max_key_length; len > 5; --len) {
        const std::string key(len, 'a');
        CHECK(t.erase(key));
        ref.erase(key);
    }
    CHECK(matches(t, ref, rng, 2, 40));
}

// Random insert / duplicate-insert / update / erase / lookup mix against std::map.
static void test_random_operations() {
    for (std::size_t alphabet : {2u, 4u, 26u}) {
        for (std::size_t max_len : {3u, 12u, 60u, 254u}) {
            std::mt19937_64 rng(1000 * alphabet + max_len + g_seed_offset);
            HotTrie t;
            Ref ref;
            for (int step = 0; step < 3000; ++step) {
                const std::string key = random_key(rng, alphabet, max_len);
                const Value value = rng();
                switch (rng() % 5) {
                case 0:
                case 1: { // insert
                    const bool fresh = ref.emplace(key, value).second;
                    CHECK(t.insert(key, value) == fresh);
                    break;
                }
                case 2: { // update
                    const auto it = ref.find(key);
                    if (it != ref.end()) it->second = value;
                    CHECK(t.update(key, value) == (it != ref.end()));
                    break;
                }
                case 3: { // erase
                    CHECK(t.erase(key) == (ref.erase(key) == 1));
                    break;
                }
                default: { // lookup
                    const auto it = ref.find(key);
                    const auto got = t.lookup(key);
                    CHECK(got.has_value() == (it != ref.end()));
                    if (got && it != ref.end()) CHECK(*got == it->second);
                    break;
                }
                }
                if (step % 500 == 499 && !matches(t, ref, rng, alphabet, max_len)) {
                    std::cerr << "  (alphabet " << alphabet << ", max_len " << max_len
                              << ", step " << step << ")\n";
                    ++failures;
                    return;
                }
            }
            CHECK(matches(t, ref, rng, alphabet, max_len));
            // Drain to empty, then reuse.
            for (const auto& [k, v] : Ref(ref)) {
                (void)v;
                CHECK(t.erase(k));
                ref.erase(k);
            }
            CHECK(t.size() == 0);
            CHECK(scan(t, "", 10).empty());
            CHECK(t.insert("again", 1));
        }
    }
}

// Many entries in one trie (several HOT node levels), then destruction.
static void test_bulk_and_destroy() {
    std::mt19937_64 rng(5 + g_seed_offset);
    Ref ref;
    HotTrie t;
    while (ref.size() < 20000) {
        const std::string key = random_key(rng, 26, 16);
        const Value value = rng();
        if (ref.emplace(key, value).second) CHECK(t.insert(key, value));
    }
    CHECK(matches(t, ref, rng, 26, 16));
}

int main(int argc, char** argv) {
    if (argc > 1) g_seed_offset = std::stoull(argv[1]);
    std::cout << "HotTrie backend: " << HotTrie::backend() << '\n';
    test_scan_appends();
    test_tiny();
    test_unsupported_keys();
    test_long_and_prefix_keys();
    test_random_operations();
    test_bulk_and_destroy();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "hot_trie tests passed\n";
    return 0;
}
