// Messages the server writes to a consumer FIFO (PROTOCOL.md, section 3 "Deliveries").
// Plain data only: turning them into bytes and back is the message codec's job.
export module delivery_messages;

import std;
import protocol_types;

export struct DeliverMessage {
    static constexpr MessageType type = MessageType::Deliver;

    std::uint32_t offset{};
    std::vector<std::byte> key;
    std::vector<std::byte> value;

    bool operator==(const DeliverMessage&) const = default;
};

// Tells the consumer the server is going away: it has no fields, the type is the message.
export struct ShutdownMessage {
    static constexpr MessageType type = MessageType::Shutdown;

    bool operator==(const ShutdownMessage&) const = default;
};

// Everything a consumer can read from its FIFO; std::visit makes the caller handle each case.
export using Delivery = std::variant<DeliverMessage, ShutdownMessage>;
