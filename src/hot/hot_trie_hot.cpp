// HotTrie backend backed by the authors' single-threaded HOT (third_party/hot).
// Built when LITS_USE_HOT=ON; requires x86-64 AVX2 + BMI2 and GCC/Clang on Linux.
// This is the only file that includes HOT headers, and the only one compiled with
// -march=${LITS_HOT_ARCH}.
#include "lits/hot/hot_trie.hpp"

#include "hot_trie_common.hpp"

// Standard headers that HOT's headers use without including themselves.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <numeric>
#include <set>
#include <string>
#include <utility>
#if __has_include(<byteswap.h>)
#include <byteswap.h>
#endif
#include <immintrin.h>

#include <hot/singlethreaded/HOTSingleThreaded.hpp>

namespace lits {
namespace {

// HOT indexes 63-bit "tuple identifiers". We store a pointer to an Entry that owns
// the key bytes and the value, and tell HOT how to get the key back from it.
struct Entry {
    std::string key; // c_str() is the NUL-terminated key HOT reads
    Value value;
};

template <typename EntryPtr>
struct EntryKeyExtractor {
    const char* operator()(const EntryPtr& entry) const { return entry->key.c_str(); }
};

using Trie = hot::singlethreaded::HOTSingleThreaded<Entry*, EntryKeyExtractor>;

// A NUL-terminated copy of a validated key (string_view need not be terminated).
struct KeyBuf {
    char data[max_key_length + 1];
    explicit KeyBuf(std::string_view key, const char* what) {
        check_hot_key(key, what);
        std::memcpy(data, key.data(), key.size());
        data[key.size()] = '\0';
    }
};

} // namespace

struct HotTrie::Impl {
    Trie trie;
    std::size_t size = 0;

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    // HOT stores tids only; it never frees what they point to. Free every entry
    // here, then let ~Trie release its own nodes.
    ~Impl() {
        const auto end = trie.end();
        for (auto it = trie.begin(); it != end; ++it) delete *it;
    }

    // The entry for `key`, or nullptr. `key` must be a NUL-terminated validated key.
    Entry* find(const char* key) {
        const auto found = trie.lookup(key);
        return found.mIsValid ? found.mValue : nullptr;
    }

    template <class Iterator>
    void emit(Iterator it, std::size_t limit, std::vector<Record>& out) const {
        const auto end = trie.end();
        for (std::size_t taken = 0; it != end && taken < limit; ++it, ++taken) {
            const Entry* entry = *it;
            out.push_back(Record{entry->key, entry->value});
        }
    }
};

HotTrie::HotTrie() : impl_(std::make_unique<Impl>()) {}
HotTrie::~HotTrie() = default;
HotTrie::HotTrie(HotTrie&&) noexcept = default;
HotTrie& HotTrie::operator=(HotTrie&&) noexcept = default;

bool HotTrie::insert(std::string_view key, Value value) {
    check_hot_key(key, "HotTrie::insert");
    auto entry = std::make_unique<Entry>(Entry{std::string(key), value});
    // HOT returns false and stores nothing when the key already exists.
    if (!impl_->trie.insert(entry.get())) return false;
    entry.release(); // now owned by the trie (freed in ~Impl or erase)
    ++impl_->size;
    return true;
}

std::optional<Value> HotTrie::lookup(std::string_view key) const {
    const KeyBuf buf(key, "HotTrie::lookup");
    const Entry* entry = impl_->find(buf.data);
    if (entry == nullptr) return std::nullopt;
    return entry->value;
}

bool HotTrie::update(std::string_view key, Value value) {
    const KeyBuf buf(key, "HotTrie::update");
    Entry* entry = impl_->find(buf.data);
    if (entry == nullptr) return false;
    entry->value = value; // the key is unchanged, so the trie structure is too
    return true;
}

bool HotTrie::erase(std::string_view key) {
    const KeyBuf buf(key, "HotTrie::erase");
    Entry* entry = impl_->find(buf.data);
    if (entry == nullptr) return false;
    // Remove by the caller's key copy: `entry->key` dies with the entry below.
    if (!impl_->trie.remove(static_cast<const char*>(buf.data))) {
        throw std::logic_error("HotTrie::erase: HOT lost a key it had just found");
    }
    delete entry;
    --impl_->size;
    return true;
}

void HotTrie::scan(std::string_view lower_bound, std::size_t limit,
                   std::vector<Record>& out) const {
    if (lower_bound.empty()) {
        if (limit > 0) impl_->emit(impl_->trie.begin(), limit, out);
        return;
    }
    const KeyBuf buf(lower_bound, "HotTrie::scan lower bound");
    if (limit == 0 || impl_->size == 0) return;
    if (impl_->size == 1) {
        // Upstream lower_bound() decides a one-entry trie with the comparison reversed
        // (it keeps the entry when entry <= bound), so answer that case ourselves.
        const Entry* only = *impl_->trie.begin();
        if (std::string_view(only->key) >= lower_bound) {
            out.push_back(Record{only->key, only->value});
        }
        return;
    }
    impl_->emit(impl_->trie.lower_bound(static_cast<const char*>(buf.data)), limit, out);
}

std::size_t HotTrie::size() const noexcept { return impl_->size; }

const char* HotTrie::backend() noexcept {
    return "HOT single-threaded (speedskater/hot, vendored)";
}

} // namespace lits
