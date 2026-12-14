// Replies the server writes to a client's reply FIFO (PROTOCOL.md, section 3 "Replies").
// Plain data only: turning them into bytes and back is the message codec's job.
export module reply_messages;

import std;
import protocol_types;

// The request succeeded and has nothing to return.
export struct OkReply {
    static constexpr MessageType type = MessageType::Ok;

    bool operator==(const OkReply&) const = default;
};

// The request failed: the client maps `code` to its exit code and prints `message` to stderr.
export struct ErrReply {
    static constexpr MessageType type = MessageType::Err;

    ErrorType code{};
    std::string message;

    bool operator==(const ErrReply&) const = default;
};

// Answer to LIST. The wire form is a u16 count followed by the names, and it must fit in
// one frame (PROTOCOL.md, section 6): the codec checks that, this struct does not.
export struct TopicsReply {
    static constexpr MessageType type = MessageType::Topics;

    std::vector<std::string> topics;

    bool operator==(const TopicsReply&) const = default;
};

// Answer to INFO: where a subscriber is and which FIFO it reads from.
export struct ClientInfoReply {
    static constexpr MessageType type = MessageType::ClientInfo;

    std::string subscriber;
    std::string topic;
    std::uint32_t offset{};
    std::string prefix;
    std::string ipc;

    bool operator==(const ClientInfoReply&) const = default;
};

// Everything a client can read from its reply FIFO; std::visit makes the caller handle each case.
export using Reply = std::variant<OkReply, ErrReply, TopicsReply, ClientInfoReply>;
