#pragma once

#include "lits/types.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace lits::bench {

// Bytes that libart requested from malloc/calloc, computed by walking the tree.
// Allocator rounding and bookkeeping are not included.
struct ArtMemory {
    std::size_t tree_header_bytes = 0; // The art_tree struct (root pointer, size).
    std::size_t inner_node_bytes = 0;  // Node4/16/48/256 structs.
    std::size_t leaf_header_bytes = 0; // Per leaf: value pointer and key length.
    std::size_t key_bytes = 0;         // Original key bytes copied into leaves.
    std::size_t terminator_bytes = 0;  // The extra NUL byte stored per key.
    std::size_t inner_nodes = 0;
    std::size_t leaves = 0;

    // Everything except the original key bytes.
    [[nodiscard]] std::size_t structure_bytes() const {
        return tree_header_bytes + inner_node_bytes + leaf_header_bytes + terminator_bytes;
    }
};

// Owner: Oyshi. Adapter around upstream libart (https://github.com/armon/libart)
// for the ART baseline. See benchmarks/adapters/art/README.md.
//
// Keys: the project's supported keys (nonempty, bytes 1..127). libart needs that
// no stored key is a prefix of another, so each key is passed with its trailing
// NUL byte (std::string::c_str()), as upstream's own tests do. NUL sorts before
// every supported byte, so libart's order matches the project's byte order.
//
// Values: libart stores a void* per key and returns NULL for a miss. The adapter
// stores `value + 1` directly in the pointer, so no separate allocation is made
// and value 0 stays distinguishable from a miss. Value UINT64_MAX is rejected.
//
// Ownership: libart copies key bytes into its leaves; the caller's string is not
// referenced after a call returns. The adapter owns the tree and frees it.
class ArtIndex {
public:
    static constexpr Value max_value = static_cast<Value>(-1) - 1;

    ArtIndex();
    ~ArtIndex();
    ArtIndex(const ArtIndex&) = delete;
    ArtIndex& operator=(const ArtIndex&) = delete;
    ArtIndex(ArtIndex&&) = delete;
    ArtIndex& operator=(ArtIndex&&) = delete;

    // libart has no bulk build. Inserts sorted, unique records one by one into an
    // empty index. Throws std::invalid_argument for unsorted or duplicate records,
    // an unsupported key or value, or a nonempty index; then the index is unchanged.
    void bulkload(const std::vector<Record>& records);

    // Returns false, leaving the stored value unchanged, if the key exists.
    // Throws std::invalid_argument for an unsupported key or value.
    [[nodiscard]] bool insert(const std::string& key, Value value);

    // Throws std::invalid_argument for an unsupported key. Safe for any supported
    // key: a key shorter than the longest stored key is first copied into a
    // NUL-padded buffer, because upstream art_search can read past the end of a
    // short missing key (libart issue #42; see the README).
    [[nodiscard]] std::optional<Value> lookup(const std::string& key) const;

    // Benchmark paths that skip the per-operation byte scan and the padding copy.
    // Preconditions (violations are undefined behavior): the key is supported and
    // the value is at most max_value; for lookup_unchecked, the key is stored in
    // the index or at least as long as the longest stored key. The benchmark only
    // looks up stored keys.
    [[nodiscard]] bool insert_unchecked(const std::string& key, Value value);
    [[nodiscard]] std::optional<Value> lookup_unchecked(const std::string& key) const;

    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] ArtMemory memory() const;

    // All records in libart's iteration order (for correctness tests).
    [[nodiscard]] std::vector<Record> ordered_records() const;

private:
    struct Tree; // Wraps libart's art_tree, so art.h stays out of this header.
    std::unique_ptr<Tree> tree_;
    std::size_t max_key_size_ = 0; // Longest key inserted (keys are never removed).
};

// Nonempty, bytes 1..127, and shorter than INT_MAX bytes (libart takes the length,
// including the terminator, as an int).
[[nodiscard]] bool is_supported_key(const std::string& key);

} // namespace lits::bench
