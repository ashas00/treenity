// The consumers of a topic, indexed by their key prefix (subject VI.9, ADR 0007).
export module prefix_index;

import std;

// Finds every subscriber whose prefix starts a message key. A trie: each node stands for one
// byte of a prefix, so match() walks at most key.size() nodes however many subscribers there
// are. Subscribers with an empty prefix are kept apart and added without a walk (VI.9).
// Prefixes and keys are bytes, not text: `--raw` keys may hold any byte.
// Not thread-safe: the topic's thread owns it (ADR 0006).
export class PrefixIndex {
public:
    // A subscriber is added once: the server refuses a second subscriber with the same name
    // (subject VIII.1).
    void add(std::span<const std::byte> prefix, std::string subscriber) {
        if (prefix.empty()) {
            empty_prefix_.push_back(std::move(subscriber));
            return;
        }
        Node* node = &root_;
        for (const std::byte byte : prefix) {
            auto& child = node->children[byte];
            if (!child) {
                child = std::make_unique<Node>();
                ++node_count_;
            }
            node = child.get();
        }
        node->subscribers.push_back(std::move(subscriber));
    }

    // Returns whether the subscriber was there. Nodes left with no subscriber and no child are
    // deleted, so the trie holds only the prefixes in use.
    [[nodiscard]] bool remove(std::span<const std::byte> prefix, std::string_view subscriber) {
        if (prefix.empty()) {
            return erase_one(empty_prefix_, subscriber);
        }
        // The nodes on the way down, so the empty ones can be deleted on the way back up:
        // path[depth] is reached from path[depth - 1] by prefix[depth - 1].
        std::vector<Node*> path{&root_};
        for (const std::byte byte : prefix) {
            const auto child = path.back()->children.find(byte);
            if (child == path.back()->children.end()) {
                return false;
            }
            path.push_back(child->second.get());
        }
        if (!erase_one(path.back()->subscribers, subscriber)) {
            return false;
        }
        for (std::size_t depth = prefix.size(); depth > 0; --depth) {
            const Node* node = path[depth];
            if (!node->subscribers.empty() || !node->children.empty()) {
                break;
            }
            path[depth - 1]->children.erase(prefix[depth - 1]);
            --node_count_;
        }
        return true;
    }

    // Every subscriber whose prefix starts key: those with an empty prefix first, then from the
    // shortest prefix to the longest, which is also the order of their nodes on the way down.
    [[nodiscard]] std::vector<std::string> match(std::span<const std::byte> key) const {
        std::vector<std::string> result = empty_prefix_;
        const Node* node = &root_;
        for (const std::byte byte : key) {
            const auto child = node->children.find(byte);
            if (child == node->children.end()) {
                break;
            }
            node = child->second.get();
            result.insert(result.end(), node->subscribers.begin(), node->subscribers.end());
        }
        return result;
    }

    // Nodes below the root; lets the tests check that remove() frees what add() built.
    [[nodiscard]] std::size_t node_count() const { return node_count_; }

private:
    struct Node {
        // Whose prefix ends at this node.
        std::vector<std::string> subscribers;
        // A map, not an array of 256 pointers: a node keeps only the bytes that follow it in
        // some prefix, and most nodes have one child (ADR 0007).
        std::map<std::byte, std::unique_ptr<Node>> children;
    };

    static bool erase_one(std::vector<std::string>& names, std::string_view name) {
        const auto found = std::ranges::find(names, name);
        if (found == names.end()) {
            return false;
        }
        names.erase(found);
        return true;
    }

    std::vector<std::string> empty_prefix_;
    // Stands for the empty prefix, whose subscribers live in empty_prefix_ instead.
    Node root_;
    std::size_t node_count_ = 0;
};
