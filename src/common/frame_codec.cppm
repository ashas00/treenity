// Frame layout, PROTOCOL.md section 2: [u32 len][u8 type][payload]
export module frame_codec;

import std;
import byte_reader;
import byte_writer;
import protocol_constants;
import protocol_types;

// The ranges of PROTOCOL.md section 3. Each range is contiguous, so a code outside all three
// is not a known message type.
export constexpr bool is_request(MessageType type) {
    return type >= MessageType::Create && type <= MessageType::Disconnect;
}

export constexpr bool is_reply(MessageType type) {
    return type >= MessageType::Ok && type <= MessageType::ClientInfo;
}

export constexpr bool is_delivery(MessageType type) {
    return type >= MessageType::Deliver && type <= MessageType::Shutdown;
}

export constexpr bool is_known_message_type(std::uint8_t code) {
    const auto type = static_cast<MessageType>(code);
    return is_request(type) || is_reply(type) || is_delivery(type);
}

// len counts the bytes after the len field: type + payload.
export struct FrameHeader {
    std::uint32_t len;
    MessageType type;

    std::size_t payload_size() const { return len - kTypeFieldSize; }

    bool operator==(const FrameHeader&) const = default;
};

// The largest payload that still fits in one frame.
export inline constexpr std::size_t kMaxPayloadSize = kMaxFrameSize - kFrameHeaderSize;

// Builds a complete frame. Returns nothing if it would be larger than kMaxFrameSize.
export std::optional<std::vector<std::byte>> encode_frame(MessageType type,
                                                          std::span<const std::byte> payload) {
    if (payload.size() > kMaxPayloadSize) {
        return std::nullopt;
    }
    ByteWriter header;
    // Both fit: the header is 5 bytes and a ByteWriter holds a whole frame.
    (void)header.put_u32(static_cast<std::uint32_t>(kTypeFieldSize + payload.size()));
    (void)header.put_u8(std::to_underlying(type));

    std::vector<std::byte> frame;
    frame.reserve(kFrameHeaderSize + payload.size());
    frame.append_range(header.bytes());
    frame.append_range(payload);
    return frame;
}

// Reads the header from the start of a frame. Returns nothing, and the server answers
// ERR BAD_REQUEST, if the buffer is shorter than a header, len is 0 or makes the frame larger
// than kMaxFrameSize, or the type is not a known message type.
export std::optional<FrameHeader> decode_frame_header(std::span<const std::byte> frame) {
    ByteReader reader{frame};
    const auto len = reader.get_u32();
    const auto code = reader.get_u8();
    if (!len || !code) {
        return std::nullopt;
    }
    if (*len < kTypeFieldSize || *len > kMaxFrameSize - kLenFieldSize) {
        return std::nullopt;
    }
    if (!is_known_message_type(*code)) {
        return std::nullopt;
    }
    return FrameHeader{*len, static_cast<MessageType>(*code)};
}
