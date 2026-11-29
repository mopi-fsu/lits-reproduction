#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace lits {

using Value = std::uint64_t;

struct Record {
    std::string key;
    Value value;
};

inline constexpr std::size_t compact_leaf_capacity = 16;

// Longest key the index accepts. HOT stores keys as C strings in a 255-byte area
// (including the NUL), so longer keys cannot be told apart. The limit is the same
// for every build, with or without HOT, so behavior does not depend on the backend.
inline constexpr std::size_t max_key_length = 254;

} // namespace lits
