// Topics and their messages, kept in memory (subject VI.4, VI.7, VIII.5).
export module topic_log;

import std;
import protocol_types;

// One message of a topic, as DELIVER sends it (PROTOCOL.md section 3).
export struct Message {
    std::uint32_t offset;
    std::vector<std::byte> key;
    std::vector<std::byte> value;
};

// The messages of one topic, append-only: offsets are 0, 1, 2, ... in append order and never
// change. One thread appends while others read for delivery, so every access takes the mutex.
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

// All topics of the server, in creation order (LIST prints them in that order).
// Not thread-safe: in M1 only the request loop uses it. Which threads may use it from M3 on is
// for the threading model, ADR 0006.
// Names are not checked here: the request handler answers BAD_REQUEST for an invalid one.
export class TopicRegistry {
public:
    // Fails with TopicExists, which the handler sends back as ERR TOPIC_EXISTS.
    [[nodiscard]] std::expected<TopicLog*, ErrorType> create(std::string_view name) {
        if (find(name) != nullptr) {
            return std::unexpected{ErrorType::TopicExists};
        }
        topics_.push_back(std::make_unique<TopicLog>(std::string{name}));
        return topics_.back().get();
    }

    // nullptr if there is no such topic. A linear search: topics are few, and the subject grades
    // other structures (the client hashmap and the prefix index, M2).
    [[nodiscard]] TopicLog* find(std::string_view name) const {
        for (const auto& topic : topics_) {
            if (topic->name() == name) {
                return topic.get();
            }
        }
        return nullptr;
    }

    [[nodiscard]] std::vector<std::string> names() const {
        std::vector<std::string> result;
        result.reserve(topics_.size());
        for (const auto& topic : topics_) {
            result.push_back(topic->name());
        }
        return result;
    }

private:
    // unique_ptr, not TopicLog itself: a TopicLog cannot move (std::mutex cannot), and the
    // pointers that create() and find() return must stay valid when the vector grows.
    std::vector<std::unique_ptr<TopicLog>> topics_;
};
