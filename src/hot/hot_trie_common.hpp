#pragma once

// Private to src/hot/: key rules shared by both HotTrie backends.

#include "lits/types.hpp"

#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lits {

// Throws std::invalid_argument unless `key` is nonempty, within max_key_length, and
// free of NUL bytes (HOT keys are C strings).
inline void check_hot_key(std::string_view key, const char* what) {
    if (key.empty()) {
        throw std::invalid_argument(std::string(what) + ": key is empty");
    }
    if (key.size() > max_key_length) {
        throw std::invalid_argument(std::string(what) + ": key is longer than " +
                                    std::to_string(max_key_length) + " bytes");
    }
    if (std::memchr(key.data(), 0, key.size()) != nullptr) {
        throw std::invalid_argument(std::string(what) + ": key contains a NUL byte");
    }
}

} // namespace lits
