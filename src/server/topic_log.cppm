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
// change. It has no lock: only its topic's thread uses it (ADR 0006).
export class TopicLog {
public:
    explicit TopicLog(std::string name) : name_{std::move(name)} {}

    [[nodiscard]] const std::string& name() const { return name_; }

    // Taken by value and moved in: a caller that no longer needs the key or value copies nothing.
    std::uint32_t append(std::vector<std::byte> key, std::vector<std::byte> value) {
        // Offsets are u32 on the wire; memory runs out long before 4 billion messages.
        const auto offset = static_cast<std::uint32_t>(messages_.size());
        messages_.push_back(Message{offset, std::move(key), std::move(value)});
        return offset;
    }

    // Null if there is no such message. Valid only until the next append, which may move the
    // messages to a bigger buffer.
    [[nodiscard]] const Message* read(std::uint32_t offset) const {
        if (offset >= messages_.size()) {
            return nullptr;
        }
        return &messages_[offset];
    }

    [[nodiscard]] std::uint32_t size() const { return static_cast<std::uint32_t>(messages_.size()); }

private:
    std::string name_;
    std::vector<Message> messages_;
};
