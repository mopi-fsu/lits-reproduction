#pragma once

#include "lits/types.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace lits {

// Result of CompactLeaf::insert, agreed with Bach (core). The core promotes the
// leaf only on `full`; `duplicate` means the key is already stored.
enum class LeafInsert { inserted, duplicate, full };

// Owner: Oyshi. The paper's compact leaf (Sections 3.1, 3.3, 4.1): an exactly
// sized array of h-pointers in key order. Each h-pointer is one 64-bit word: a
// 16-bit hash of the key in the top bits and a 48-bit pointer to a kv-entry in
// the low bits. A kv-entry holds the 64-bit value followed by the key bytes and a
// NUL, as in the authors' code. Lookup compares the 16-bit hashes in order and
// reads a kv-entry only on a hash match, then compares the full key. A leaf with
// k keys has exactly k slots; an insert builds a new array with one more slot.
// See docs/interfaces.md for what differs from the authors' implementation.
class CompactLeaf {
public:
    CompactLeaf() noexcept = default;
    ~CompactLeaf();
    // Deep copy: the copy owns its own kv-entries.
    CompactLeaf(const CompactLeaf& other);
    CompactLeaf& operator=(const CompactLeaf& other);
    CompactLeaf(CompactLeaf&& other) noexcept;
    CompactLeaf& operator=(CompactLeaf&& other) noexcept;

    // Returns `inserted`, `duplicate` (key already stored, even if the leaf is
    // full), or `full`. Only `inserted` changes the leaf, and it copies the key.
    // Throws std::invalid_argument for an unsupported key. [[nodiscard]] makes the
    // compiler warn if a caller ignores the result, since ignoring `full` would
    // silently drop the key.
    [[nodiscard]] LeafInsert insert(std::string_view key, Value value);
    // Throws std::invalid_argument for an unsupported key.
    [[nodiscard]] std::optional<Value> lookup(std::string_view key) const;
    // Inclusive lower bound, ascending order, at most limit records. An empty
    // lower bound starts at the first record; any other unsupported lower bound
    // throws std::invalid_argument, even when limit is zero.
    [[nodiscard]] std::vector<Record> scan(std::string_view lower_bound,
                                           std::size_t limit) const;

    [[nodiscard]] std::size_t size() const noexcept { return count_; }
    // Bytes requested from the allocator: this object, the h-pointer array, and
    // every kv-entry (8-byte value + key + NUL). Allocator overhead is excluded.
    [[nodiscard]] std::size_t memory_bytes() const noexcept;

private:
    void clear() noexcept;

    std::uint32_t count_ = 0;                // Number of keys = number of slots.
    std::unique_ptr<std::uint64_t[]> slots_; // h-pointers, sorted by key, unique.
};

namespace detail {
// The 16-bit key hash stored in an h-pointer. Same formula as `hashStr` in the
// authors' code (lits_utils.hpp): the key length truncated to 16 bits, XOR the
// bytes at positions len/2, 2*len/3 and 4*len/5 of that length. Exposed for tests.
[[nodiscard]] std::uint16_t compact_leaf_hash(std::string_view key) noexcept;
} // namespace detail

} // namespace lits
