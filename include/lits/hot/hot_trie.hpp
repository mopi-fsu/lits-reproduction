#pragma once

#include "lits/types.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace lits {

// A flat, ordered key -> value store used as the "HOT subtrie" of the index: it holds
// every record of one group of keys. Single-threaded. Owns copies of all keys.
//
// Two backends share this interface and are selected at configure time:
//   - LITS_USE_HOT=ON : the authors' HOT library (third_party/hot), x86-64 AVX2/BMI2.
//   - LITS_USE_HOT=OFF: a portable std::map stand-in. It is NOT HOT; never report its
//     performance as HOT/LITS results. `backend()` says which one was built.
//
// Keys must be nonempty, at most `max_key_length` bytes, with no NUL byte; otherwise
// insert/lookup/update/erase throw std::invalid_argument. Order is byte order.
// A moved-from HotTrie may only be destroyed or assigned to.
class HotTrie {
public:
    HotTrie();
    ~HotTrie();
    HotTrie(HotTrie&&) noexcept;
    HotTrie& operator=(HotTrie&&) noexcept;
    HotTrie(const HotTrie&) = delete;
    HotTrie& operator=(const HotTrie&) = delete;

    bool insert(std::string_view key, Value value); // false (unchanged) if the key exists
    std::optional<Value> lookup(std::string_view key) const;
    bool update(std::string_view key, Value value); // false if the key is missing
    bool erase(std::string_view key);               // false if the key is missing

    // Appends at most `limit` records with key >= lower_bound, ascending, to `out`.
    // An empty lower bound starts at the first record; any other bound follows the
    // key rules above (throws std::invalid_argument).
    void scan(std::string_view lower_bound, std::size_t limit, std::vector<Record>& out) const;

    std::size_t size() const noexcept;

    // Human-readable backend name for benchmark metadata.
    static const char* backend() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace lits
