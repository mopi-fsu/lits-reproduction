#include "art_index.hpp"

#include <art.h>

#include <climits>
#include <cstdint>
#include <memory>
#include <new>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace lits::bench {

struct ArtIndex::Tree {
    art_tree art;
};

namespace {

static_assert(sizeof(void*) == sizeof(Value),
              "The ART adapter stores values inside 64-bit pointers");

// Mirrors the leaf tagging in libart's art.c (IS_LEAF / LEAF_RAW).
bool is_leaf(const art_node* node) {
    return (reinterpret_cast<std::uintptr_t>(node) & 1U) != 0;
}

const art_leaf* leaf_raw(const art_node* node) {
    return reinterpret_cast<const art_leaf*>(reinterpret_cast<std::uintptr_t>(node) &
                                             ~static_cast<std::uintptr_t>(1));
}

void* encode(Value value) {
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(value + 1));
}

Value decode(const void* stored) {
    return static_cast<Value>(reinterpret_cast<std::uintptr_t>(stored)) - 1;
}

const unsigned char* art_key(const std::string& key) {
    return reinterpret_cast<const unsigned char*>(key.c_str());
}

// Includes the NUL terminator; is_supported_key guarantees this fits an int.
int art_key_length(const std::string& key) {
    return static_cast<int>(key.size() + 1);
}

void require_supported_key(const std::string& key) {
    if (!is_supported_key(key)) {
        throw std::invalid_argument(
            "ArtIndex: keys must be nonempty and contain only bytes 1..127");
    }
}

void require_supported_value(Value value) {
    if (value > ArtIndex::max_value) {
        throw std::invalid_argument("ArtIndex: value UINT64_MAX is not supported");
    }
}

struct Collector {
    std::vector<Record> records;
    bool failed = false;
};

// Called from C code, so no exception may escape; a nonzero return stops art_iter.
int collect_record(void* data, const unsigned char* key, std::uint32_t key_len,
                   void* value) {
    auto& collector = *static_cast<Collector*>(data);
    try {
        // key_len includes the terminator added by the adapter.
        collector.records.push_back(
            Record{std::string(reinterpret_cast<const char*>(key), key_len - 1),
                   decode(value)});
        return 0;
    } catch (...) {
        collector.failed = true;
        return 1;
    }
}

} // namespace

bool is_supported_key(const std::string& key) {
    if (key.empty() || key.size() >= static_cast<std::size_t>(INT_MAX)) return false;
    for (const char c : key) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 1 || byte > 127) return false;
    }
    return true;
}

ArtIndex::ArtIndex() : tree_(std::make_unique<Tree>()) {
    art_tree_init(&tree_->art);
}

ArtIndex::~ArtIndex() {
    art_tree_destroy(&tree_->art);
}

void ArtIndex::bulkload(const std::vector<Record>& records) {
    if (size() != 0) throw std::invalid_argument("ArtIndex: bulkload needs an empty index");
    for (std::size_t i = 0; i < records.size(); ++i) {
        require_supported_key(records[i].key);
        require_supported_value(records[i].value);
        if (i > 0 && !(std::string_view(records[i - 1].key) < records[i].key)) {
            throw std::invalid_argument(
                "ArtIndex: bulkload records must be sorted and unique");
        }
    }
    for (const auto& record : records) {
        // Cannot fail: validated above and the index started empty.
        static_cast<void>(insert_unchecked(record.key, record.value));
    }
}

bool ArtIndex::insert(const std::string& key, Value value) {
    require_supported_key(key);
    require_supported_value(value);
    return insert_unchecked(key, value);
}

std::optional<Value> ArtIndex::lookup(const std::string& key) const {
    require_supported_key(key);
    if (key.size() >= max_key_size_) return lookup_unchecked(key);
    // art_search may read key[depth] for any depth up to the longest stored key,
    // even past a shorter key's end. Padding with NULs keeps those reads in
    // bounds; the final leaf comparison uses the real length, so results match.
    std::string padded(max_key_size_, '\0');
    padded.replace(0, key.size(), key);
    void* stored = art_search(&tree_->art, art_key(padded), art_key_length(key));
    if (stored == nullptr) return std::nullopt;
    return decode(stored);
}

bool ArtIndex::insert_unchecked(const std::string& key, Value value) {
    // art_insert_no_replace returns the existing (nonnull, encoded) value for a
    // duplicate and leaves it in place; NULL means a new leaf was added.
    // (libart does not check calloc results, so allocation failure is not
    // reported; see the README.)
    if (art_insert_no_replace(&tree_->art, art_key(key), art_key_length(key),
                              encode(value)) != nullptr) {
        return false;
    }
    if (key.size() > max_key_size_) max_key_size_ = key.size();
    return true;
}

std::optional<Value> ArtIndex::lookup_unchecked(const std::string& key) const {
    void* stored = art_search(&tree_->art, art_key(key), art_key_length(key));
    if (stored == nullptr) return std::nullopt;
    return decode(stored);
}

std::size_t ArtIndex::size() const {
    return static_cast<std::size_t>(tree_->art.size);
}

ArtMemory ArtIndex::memory() const {
    ArtMemory memory;
    memory.tree_header_bytes = sizeof(art_tree);
    // Iterative walk, mirroring destroy_node in libart's art.c.
    std::vector<const art_node*> pending;
    if (tree_->art.root != nullptr) pending.push_back(tree_->art.root);
    while (!pending.empty()) {
        const art_node* node = pending.back();
        pending.pop_back();
        if (is_leaf(node)) {
            const art_leaf* leaf = leaf_raw(node);
            ++memory.leaves;
            memory.leaf_header_bytes += sizeof(art_leaf);
            memory.key_bytes += leaf->key_len - 1;
            memory.terminator_bytes += 1;
            continue;
        }
        ++memory.inner_nodes;
        switch (node->type) {
        case NODE4: {
            const auto* n = reinterpret_cast<const art_node4*>(node);
            memory.inner_node_bytes += sizeof(art_node4);
            for (int i = 0; i < node->num_children; ++i) pending.push_back(n->children[i]);
            break;
        }
        case NODE16: {
            const auto* n = reinterpret_cast<const art_node16*>(node);
            memory.inner_node_bytes += sizeof(art_node16);
            for (int i = 0; i < node->num_children; ++i) pending.push_back(n->children[i]);
            break;
        }
        case NODE48: {
            const auto* n = reinterpret_cast<const art_node48*>(node);
            memory.inner_node_bytes += sizeof(art_node48);
            for (int i = 0; i < 256; ++i) {
                if (n->keys[i] != 0) pending.push_back(n->children[n->keys[i] - 1]);
            }
            break;
        }
        case NODE256: {
            const auto* n = reinterpret_cast<const art_node256*>(node);
            memory.inner_node_bytes += sizeof(art_node256);
            for (int i = 0; i < 256; ++i) {
                if (n->children[i] != nullptr) pending.push_back(n->children[i]);
            }
            break;
        }
        default:
            throw std::logic_error("ArtIndex: unknown libart node type");
        }
    }
    return memory;
}

std::vector<Record> ArtIndex::ordered_records() const {
    Collector collector;
    collector.records.reserve(size());
    art_iter(&tree_->art, collect_record, &collector);
    if (collector.failed) throw std::bad_alloc();
    return std::move(collector.records);
}

} // namespace lits::bench
