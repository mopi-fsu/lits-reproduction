#pragma once

#include "lits/hot/hot_trie.hpp"
#include "lits/leaf/compact_leaf.hpp"
#include "lits/model/hpt.hpp"
#include "lits/types.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lits {

// What a slot currently holds. See docs/interfaces.md ("Core node model").
enum class NodeKind {
    empty,         // nothing stored
    single_record, // exactly one record, key owned inline by the slot
    learned_node,  // model + child slots; children are routed by prediction
    compact_leaf,  // up to compact_leaf_capacity records (Oyshi's CompactLeaf)
    hot_subtrie    // flat HOT subtrie for key ranges the model cannot separate
};

const char* to_string(NodeKind kind) noexcept;

struct LearnedNode;
struct HotSubtrie;

// One position in the tree. A slot exclusively owns whatever it holds, including
// the key bytes of a single record. Move-only: a moved-from slot is empty, and
// destroying/resetting a slot releases its entire subtree. Not copyable because
// a deep copy of a subtree is never needed and would hide accidental O(n) work.
class Slot {
public:
    Slot() noexcept;
    ~Slot();
    Slot(Slot&& other) noexcept;
    Slot& operator=(Slot&& other) noexcept;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;

    // Copies `key` into the slot; the caller's storage is not retained.
    static Slot single(std::string_view key, Value value);
    static Slot learned(std::unique_ptr<LearnedNode> node);
    static Slot leaf(std::unique_ptr<CompactLeaf> leaf);
    static Slot hot(std::unique_ptr<HotSubtrie> subtrie);

    NodeKind kind() const noexcept { return kind_; }
    bool empty() const noexcept { return kind_ == NodeKind::empty; }

    // Accessors throw std::logic_error when the slot holds a different kind.
    Record& record();
    const Record& record() const;
    LearnedNode& learned_node();
    const LearnedNode& learned_node() const;
    CompactLeaf& compact_leaf();
    const CompactLeaf& compact_leaf() const;
    HotSubtrie& hot_subtrie();
    const HotSubtrie& hot_subtrie() const;

    void reset() noexcept;

private:
    void take(Slot& other) noexcept;

    NodeKind kind_ = NodeKind::empty;
    Record record_{};
    std::unique_ptr<LearnedNode> learned_;
    std::unique_ptr<CompactLeaf> leaf_;
    std::unique_ptr<HotSubtrie> hot_;
};

// Model-routed internal node (see docs/interfaces.md, "Routing").
struct LearnedNode {
    // Bytes shared by every key below this node. Confirmed by the core before
    // the model is asked for a prediction.
    std::string prefix;
    LocalLinearModel model;
    // Child slots; slots.size() is the `slot_count` passed to model.predict.
    std::vector<Slot> slots;
    // Exact routing boundaries, same length as `slots`. Slot s holds the keys in
    // [lows[s], lows[s+1]) (slot 0 also takes everything smaller, the last slot
    // everything larger). Non-decreasing and fixed at build time; an empty slot
    // copies the next populated slot's bound so it never wins a lookup. The model
    // only guesses the slot; the guess is verified against these bounds, because
    // floating-point CDFs are monotone only up to rounding.
    std::vector<std::string> lows;
    // Records stored below this node, maintained by insert/erase. `built_count` is
    // the count when the node was built; the index rebuilds the node when `count`
    // doubles it and collapses it into a leaf when `count` fits one.
    std::size_t count = 0;
    std::size_t built_count = 0;
};

// The paper's HOT subtrie, used when the model cannot separate a group of keys. It is
// flat: one HotTrie holds every record of the group, with no child slots. With
// LITS_USE_HOT=ON the HotTrie is the authors' HOT library; otherwise it is a portable
// std::map stand-in (see HotTrie::backend()) whose performance must not be reported
// as HOT/LITS results.
struct HotSubtrie {
    HotTrie trie;
    // Records in `trie` when the subtrie was built; the number now is `trie.size()`.
    // The index rebuilds the subtrie when the size doubles it (like LearnedNode).
    std::size_t built_count = 0;
};

} // namespace lits
