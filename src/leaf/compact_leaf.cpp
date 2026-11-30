#include "lits/leaf/compact_leaf.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>

namespace lits {
namespace {

static_assert(sizeof(void*) == sizeof(std::uint64_t),
              "h-pointers pack a pointer into a 64-bit word");
static_assert(sizeof(Value) == 8, "kv-entries store a 64-bit value");

// h-pointer layout, as in the authors' code: hash in bits 48..63, pointer in 0..47.
constexpr unsigned hash_shift = 48;
constexpr std::uint64_t pointer_mask = (std::uint64_t{1} << hash_shift) - 1;

// kv-entry layout, as in the authors' `kv`: the 8-byte value, then the key bytes,
// then a NUL. Supported keys contain no NUL, so the NUL marks the key's end.
constexpr std::size_t kv_value_bytes = sizeof(Value);

bool has_only_supported_bytes(std::string_view text) {
    return std::all_of(text.begin(), text.end(), [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return byte >= 1 && byte <= 127;
    });
}

void require_supported_key(std::string_view key) {
    if (key.empty() || !has_only_supported_bytes(key)) {
        throw std::invalid_argument(
            "CompactLeaf: keys must be nonempty and contain only bytes 1..127");
    }
}

unsigned char* entry_of(std::uint64_t hpointer) noexcept {
    return reinterpret_cast<unsigned char*>(static_cast<std::uintptr_t>(hpointer & pointer_mask));
}

std::uint16_t hash_of(std::uint64_t hpointer) noexcept {
    return static_cast<std::uint16_t>(hpointer >> hash_shift);
}

const char* entry_key(const unsigned char* entry) noexcept {
    return reinterpret_cast<const char*>(entry + kv_value_bytes);
}

Value entry_value(const unsigned char* entry) noexcept {
    Value value;
    std::memcpy(&value, entry, sizeof(value));
    return value;
}

std::size_t entry_bytes(std::size_t key_size) noexcept {
    return kv_value_bytes + key_size + 1;
}

void free_entry(unsigned char* entry) noexcept {
    ::operator delete(entry);
}

struct EntryDeleter {
    void operator()(unsigned char* entry) const noexcept { free_entry(entry); }
};
using OwnedEntry = std::unique_ptr<unsigned char, EntryDeleter>;

// Allocates a kv-entry holding `value` and a NUL-terminated copy of `key`.
OwnedEntry new_entry(std::string_view key, Value value) {
    OwnedEntry entry(static_cast<unsigned char*>(::operator new(entry_bytes(key.size()))));
    std::memcpy(entry.get(), &value, sizeof(value));
    std::memcpy(entry.get() + kv_value_bytes, key.data(), key.size());
    entry.get()[kv_value_bytes + key.size()] = '\0';
    return entry;
}

// Packs a hash and a kv-entry pointer into one h-pointer. The authors assume user
// pointers fit in 48 bits (true for x86-64 and arm64 user space on Linux and
// macOS); this refuses, rather than corrupts, a pointer that does not.
std::uint64_t make_hpointer(std::uint16_t hash, const unsigned char* entry) {
    const auto address = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(entry));
    if ((address & ~pointer_mask) != 0) {
        throw std::runtime_error("CompactLeaf: kv-entry address does not fit in 48 bits");
    }
    return (static_cast<std::uint64_t>(hash) << hash_shift) | address;
}

// Three-way byte comparison of a stored NUL-terminated key with `key` (whose bytes
// are 1..127): negative if stored < key, zero if equal, positive if stored > key.
int compare_stored(const char* stored, std::string_view key) noexcept {
    for (std::size_t i = 0; i < key.size(); ++i) {
        const auto s = static_cast<unsigned char>(stored[i]);
        const auto k = static_cast<unsigned char>(key[i]);
        if (s != k) return s < k ? -1 : 1; // A stored NUL (0) means stored is shorter.
    }
    return stored[key.size()] == '\0' ? 0 : 1;
}

std::string_view stored_view(const unsigned char* entry) noexcept {
    const char* key = entry_key(entry);
    return std::string_view(key, std::strlen(key));
}

} // namespace

namespace detail {

std::uint16_t compact_leaf_hash(std::string_view key) noexcept {
    // The authors compute `uint16_t ret = strlen(key)` and index with that value,
    // so the positions come from the truncated length; they stay inside the key.
    const auto length = static_cast<std::uint16_t>(key.size());
    const auto at = [&key](unsigned position) -> std::uint16_t {
        return static_cast<unsigned char>(key[position]);
    };
    const unsigned n = length;
    return static_cast<std::uint16_t>(length ^ at(n / 2) ^ at(2 * n / 3) ^ at(4 * n / 5));
}

} // namespace detail

CompactLeaf::~CompactLeaf() {
    clear();
}

void CompactLeaf::clear() noexcept {
    for (std::uint32_t i = 0; i < count_; ++i) free_entry(entry_of(slots_[i]));
    slots_.reset();
    count_ = 0;
}

CompactLeaf::CompactLeaf(const CompactLeaf& other) {
    if (other.count_ == 0) return;
    auto slots = std::make_unique<std::uint64_t[]>(other.count_);
    std::uint32_t copied = 0;
    try {
        for (; copied < other.count_; ++copied) {
            const unsigned char* source = entry_of(other.slots_[copied]);
            OwnedEntry entry = new_entry(stored_view(source), entry_value(source));
            slots[copied] = make_hpointer(hash_of(other.slots_[copied]), entry.get());
            static_cast<void>(entry.release()); // Now owned by `slots`.
        }
    } catch (...) {
        for (std::uint32_t i = 0; i < copied; ++i) free_entry(entry_of(slots[i]));
        throw;
    }
    slots_ = std::move(slots);
    count_ = other.count_;
}

CompactLeaf& CompactLeaf::operator=(const CompactLeaf& other) {
    if (this != &other) {
        CompactLeaf copy(other); // May throw; then *this is unchanged.
        *this = std::move(copy);
    }
    return *this;
}

CompactLeaf::CompactLeaf(CompactLeaf&& other) noexcept
    : count_(std::exchange(other.count_, 0)), slots_(std::move(other.slots_)) {}

CompactLeaf& CompactLeaf::operator=(CompactLeaf&& other) noexcept {
    if (this != &other) {
        clear();
        count_ = std::exchange(other.count_, 0);
        slots_ = std::move(other.slots_);
    }
    return *this;
}

LeafInsert CompactLeaf::insert(std::string_view key, Value value) {
    require_supported_key(key);

    // As in the authors' insert: walk the sorted slots comparing full keys until
    // the first larger key, which is the insert position. An equal key is a
    // duplicate, reported even when the leaf is full, so the core never promotes a
    // leaf because an existing key was inserted again.
    std::uint32_t position = count_;
    for (std::uint32_t i = 0; i < count_; ++i) {
        const int order = compare_stored(entry_key(entry_of(slots_[i])), key);
        if (order == 0) return LeafInsert::duplicate;
        if (order > 0) {
            position = i;
            break;
        }
    }
    if (count_ >= compact_leaf_capacity) return LeafInsert::full;

    // Everything that can throw happens before the leaf is modified.
    OwnedEntry entry = new_entry(key, value);
    const std::uint64_t hpointer = make_hpointer(detail::compact_leaf_hash(key), entry.get());
    auto grown = std::make_unique<std::uint64_t[]>(count_ + 1);

    std::copy(slots_.get(), slots_.get() + position, grown.get());
    grown[position] = hpointer;
    std::copy(slots_.get() + position, slots_.get() + count_, grown.get() + position + 1);
    static_cast<void>(entry.release()); // Now owned by the leaf.
    slots_ = std::move(grown);
    ++count_;
    return LeafInsert::inserted;
}

std::optional<Value> CompactLeaf::lookup(std::string_view key) const {
    require_supported_key(key);

    // The paper's search: compare the 16-bit hashes in slot order, and read a
    // kv-entry only when the hash matches, to rule out a false positive.
    const std::uint16_t hash = detail::compact_leaf_hash(key);
    for (std::uint32_t i = 0; i < count_; ++i) {
        if (hash_of(slots_[i]) != hash) continue;
        const unsigned char* entry = entry_of(slots_[i]);
        if (compare_stored(entry_key(entry), key) == 0) return entry_value(entry);
    }
    return std::nullopt;
}

std::vector<Record> CompactLeaf::scan(std::string_view lower_bound, std::size_t limit) const {
    if (!lower_bound.empty()) {
        require_supported_key(lower_bound);
    }

    // Slots are in key order, so the first slot whose key is not less than the
    // bound starts the range. An empty bound is less than every key.
    std::uint32_t first = 0;
    while (first < count_ &&
           compare_stored(entry_key(entry_of(slots_[first])), lower_bound) < 0) {
        ++first;
    }
    const std::size_t count = std::min<std::size_t>(limit, count_ - first);
    std::vector<Record> records;
    records.reserve(count);
    for (std::size_t i = first; i < first + count; ++i) {
        const unsigned char* entry = entry_of(slots_[i]);
        records.push_back(Record{std::string(stored_view(entry)), entry_value(entry)});
    }
    return records;
}

std::size_t CompactLeaf::memory_bytes() const noexcept {
    std::size_t bytes = sizeof(CompactLeaf) + count_ * sizeof(std::uint64_t);
    for (std::uint32_t i = 0; i < count_; ++i) {
        bytes += entry_bytes(std::strlen(entry_key(entry_of(slots_[i]))));
    }
    return bytes;
}

} // namespace lits
