// Requests a client writes to the server's main FIFO (PROTOCOL.md, sections 2 and 3 "Requests").
// Plain data only: turning them into bytes and back is the message codec's job.
//
// Every request starts with the sender's PID (the request header). It is the first field of each
// struct rather than a separate header struct, so a struct reads like its payload on the wire
// and one designated initializer builds a whole request.
export module request_messages;

import std;
import protocol_types;

export struct CreateRequest {
    static constexpr MessageType type = MessageType::Create;

    std::uint32_t client_pid{};
    std::string topic;

    bool operator==(const CreateRequest&) const = default;
};

export struct ListRequest {
    static constexpr MessageType type = MessageType::List;

    std::uint32_t client_pid{};

    bool operator==(const ListRequest&) const = default;
};

export struct InfoRequest {
    static constexpr MessageType type = MessageType::Info;

    std::uint32_t client_pid{};
    std::string subscriber;

    bool operator==(const InfoRequest&) const = default;
};

// A producer checks that the topic exists before it reads its input.
export struct ProduceOpenRequest {
    static constexpr MessageType type = MessageType::ProduceOpen;

    std::uint32_t client_pid{};
    std::string topic;

    bool operator==(const ProduceOpenRequest&) const = default;
};

// key and value are binary: bytes, not text.
export struct ProduceRequest {
    static constexpr MessageType type = MessageType::Produce;

    std::uint32_t client_pid{};
    std::string topic;
    std::vector<std::byte> key;
    std::vector<std::byte> value;

    bool operator==(const ProduceRequest&) const = default;
};

export struct SubscribeRequest {
    static constexpr MessageType type = MessageType::Subscribe;

    std::uint32_t client_pid{};
    std::string topic;
    std::string subscriber;
    std::string prefix; // empty = all messages
    // No value = --offset was not given. The wire spells it as has_offset + offset;
    // std::optional keeps the two from disagreeing.
    std::optional<std::uint32_t> offset;

    bool operator==(const SubscribeRequest&) const = default;
};

// The consumer has opened its FIFO and the server may start delivering.
export struct ReadyRequest {
    static constexpr MessageType type = MessageType::Ready;

    std::uint32_t client_pid{};
    std::string subscriber;

    bool operator==(const ReadyRequest&) const = default;
};

export struct CommitRequest {
    static constexpr MessageType type = MessageType::Commit;

    std::uint32_t client_pid{};
    std::string subscriber;
    std::uint32_t next_offset{}; // the offset wanted next: N + 1 after delivery N

    bool operator==(const CommitRequest&) const = default;
};

export struct DisconnectRequest {
    static constexpr MessageType type = MessageType::Disconnect;

    std::uint32_t client_pid{};
    std::string subscriber;

    bool operator==(const DisconnectRequest&) const = default;
};

// Everything the server can read from its main FIFO; std::visit makes the caller handle each case.
export using Request = std::variant<CreateRequest, ListRequest, InfoRequest, ProduceOpenRequest,
                                    ProduceRequest, SubscribeRequest, ReadyRequest, CommitRequest,
                                    DisconnectRequest>;

// COMMIT and DISCONNECT get no reply (PROTOCOL.md, section 3): the client must not wait for one,
// and the server must not open a reply FIFO nobody reads.
export [[nodiscard]] constexpr bool expects_reply(const Request& request) {
    return !std::holds_alternative<CommitRequest>(request)
        && !std::holds_alternative<DisconnectRequest>(request);
}

// The process whose reply FIFO gets the answer (PROTOCOL.md, section 2).
export [[nodiscard]] std::uint32_t sender_pid(const Request& request) {
    return std::visit([](const auto& message) { return message.client_pid; }, request);
}
