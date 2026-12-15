// The messages of a topic, kept in memory (subject VI.4, VIII.5).
export module topic_log;

import std;

// One message of a topic, as DELIVER sends it (PROTOCOL.md section 3).
export struct Message {
    std::uint32_t offset;
    std::vector<std::byte> key;
    std::vector<std::byte> value;
};

// The messages of one topic, append-only: offsets are 0, 1, 2, ... in append order and never
// change. Every access takes the mutex, so the log stays safe whichever threads use it; under
// ADR 0006 only its topic's thread does.
export class TopicLog {
public:
    explicit TopicLog(std::string name) : name_{std::move(name)} {}

    [[nodiscard]] const std::string& name() const { return name_; }

    // Taken by value and moved in: a caller that no longer needs the key or value copies nothing.
    std::uint32_t append(std::vector<std::byte> key, std::vector<std::byte> value) {
        const std::scoped_lock lock{mutex_};
        // Taken under the same lock as the push_back, so two appends never get the same offset.
        // Offsets are u32 on the wire; memory runs out long before 4 billion messages.
        const auto offset = static_cast<std::uint32_t>(messages_.size());
        messages_.push_back(Message{offset, std::move(key), std::move(value)});
        return offset;
    }

    // A copy, not a reference: once the lock is released, the next append may reallocate
    // messages_ and a reference into it would dangle.
    [[nodiscard]] std::optional<Message> read(std::uint32_t offset) const {
        const std::scoped_lock lock{mutex_};
        if (offset >= messages_.size()) {
            return std::nullopt;
        }
        return messages_[offset];
    }

    [[nodiscard]] std::uint32_t size() const {
        const std::scoped_lock lock{mutex_};
        return static_cast<std::uint32_t>(messages_.size());
    }

private:
    std::string name_;
    // mutable: read() and size() are const but still lock.
    mutable std::mutex mutex_;
    std::vector<Message> messages_;
};
