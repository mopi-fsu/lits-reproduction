// Portable HotTrie backend (LITS_USE_HOT=OFF): an ordered std::map. It exists so the
// project builds and tests on any platform; it is not HOT and not a performance
// baseline. See hot_trie_hot.cpp for the real thing.
#include "lits/hot/hot_trie.hpp"

#include "hot_trie_common.hpp"

#include <functional>
#include <map>
#include <string>

namespace lits {

struct HotTrie::Impl {
    std::map<std::string, Value, std::less<>> records;
};

HotTrie::HotTrie() : impl_(std::make_unique<Impl>()) {}
HotTrie::~HotTrie() = default;
HotTrie::HotTrie(HotTrie&&) noexcept = default;
HotTrie& HotTrie::operator=(HotTrie&&) noexcept = default;

bool HotTrie::insert(std::string_view key, Value value) {
    check_hot_key(key, "HotTrie::insert");
    return impl_->records.try_emplace(std::string(key), value).second;
}

std::optional<Value> HotTrie::lookup(std::string_view key) const {
    check_hot_key(key, "HotTrie::lookup");
    const auto it = impl_->records.find(key);
    if (it == impl_->records.end()) return std::nullopt;
    return it->second;
}

bool HotTrie::update(std::string_view key, Value value) {
    check_hot_key(key, "HotTrie::update");
    const auto it = impl_->records.find(key);
    if (it == impl_->records.end()) return false;
    it->second = value;
    return true;
}

bool HotTrie::erase(std::string_view key) {
    check_hot_key(key, "HotTrie::erase");
    const auto it = impl_->records.find(key);
    if (it == impl_->records.end()) return false;
    impl_->records.erase(it);
    return true;
}

void HotTrie::scan(std::string_view lower_bound, std::size_t limit,
                   std::vector<Record>& out) const {
    if (!lower_bound.empty()) check_hot_key(lower_bound, "HotTrie::scan lower bound");
    auto it = lower_bound.empty() ? impl_->records.begin() : impl_->records.lower_bound(lower_bound);
    for (std::size_t taken = 0; it != impl_->records.end() && taken < limit; ++it, ++taken) {
        out.push_back(Record{it->first, it->second});
    }
}

std::size_t HotTrie::size() const noexcept { return impl_->records.size(); }

const char* HotTrie::backend() noexcept { return "portable std::map stand-in (not HOT)"; }

} // namespace lits
