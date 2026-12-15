// Every message struct to and from a whole frame, PROTOCOL.md sections 2 and 3.
export module message_codec;

import std;
import byte_reader;
import byte_writer;
import delivery_messages;
import frame_codec;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_messages;

export enum class EncodeError {
    TooLarge, // the frame would be larger than kMaxFrameSize
};

// Every kind ends in ERR BAD_REQUEST on the server; the kinds are there for tests and logs.
export enum class DecodeError {
    BadHeader,     // shorter than a header, len out of range, or not a known type at all
    SizeMismatch,  // the buffer is not exactly the length its len field says
    WrongChannel,  // a known type that does not travel on this FIFO, e.g. a reply on the main FIFO
    Truncated,     // a field runs past the end of the payload
    TrailingBytes, // bytes are left after the last field
    BadValue,      // has_offset other than 0 or 1, or an ERR code that is not an ErrorType
};

namespace {

// Same idea as frame_codec's ranges: the error codes are contiguous.
constexpr bool is_error_type(std::uint8_t code) {
    return code >= std::to_underlying(ErrorType::TopicExists)
        && code <= std::to_underlying(ErrorType::BadRequest);
}

// Appends fields in the encoding of PROTOCOL.md section 2. After the first field that does not
// fit, the others are skipped and ok() stays false.
class FieldWriter {
public:
    void field(std::uint32_t value) { ok_ = ok_ && bytes_.put_u32(value); }
    void field(const std::string& text) { ok_ = ok_ && bytes_.put_str(text); }
    void field(const std::vector<std::byte>& data) { ok_ = ok_ && bytes_.put_bytes(data); }
    void field(ErrorType code) { ok_ = ok_ && bytes_.put_u8(std::to_underlying(code)); }

    // u8 has_offset, then u32 offset; offset is sent as 0 when there is none.
    void field(const std::optional<std::uint32_t>& offset) {
        ok_ = ok_ && bytes_.put_u8(offset ? 1 : 0) && bytes_.put_u32(offset.value_or(0));
    }

    // u16 count, then count x str
    void field(const std::vector<std::string>& names) {
        if (names.size() > std::numeric_limits<std::uint16_t>::max()) {
            ok_ = false;
            return;
        }
        ok_ = ok_ && bytes_.put_u16(static_cast<std::uint16_t>(names.size()));
        for (const std::string& name : names) {
            field(name);
        }
    }

    bool ok() const { return ok_; }
    std::span<const std::byte> bytes() const { return bytes_.bytes(); }

private:
    ByteWriter bytes_;
    bool ok_ = true;
};

// Reads fields in the encoding of PROTOCOL.md section 2. Keeps the first error and skips the
// fields after it, so a decoder is a plain list of reads with one check at the end.
class FieldReader {
public:
    explicit FieldReader(std::span<const std::byte> payload) : bytes_{payload} {}

    void field(std::uint32_t& out) { store(bytes_.get_u32(), out); }

    void field(std::string& out) {
        if (const auto text = read(bytes_.get_str())) {
            out = std::string{*text};
        }
    }

    void field(std::vector<std::byte>& out) {
        if (const auto data = read(bytes_.get_bytes())) {
            out.assign(data->begin(), data->end());
        }
    }

    void field(ErrorType& out) {
        const auto code = read(bytes_.get_u8());
        if (!code) {
            return;
        }
        if (!is_error_type(*code)) {
            fail(DecodeError::BadValue);
            return;
        }
        out = static_cast<ErrorType>(*code);
    }

    // has_offset 0 means "no --offset": the offset field is then ignored (PROTOCOL.md section 3).
    void field(std::optional<std::uint32_t>& out) {
        const auto has_offset = read(bytes_.get_u8());
        const auto offset = read(bytes_.get_u32());
        if (!has_offset || !offset) {
            return;
        }
        if (*has_offset > 1) {
            fail(DecodeError::BadValue);
            return;
        }
        out = *has_offset == 1 ? std::optional{*offset} : std::nullopt;
    }

    void field(std::vector<std::string>& out) {
        const auto count = read(bytes_.get_u16());
        // A count larger than the names that follow stops at the first missing one (Truncated).
        for (std::uint16_t i = 0; count && i < *count && !error_; ++i) {
            field(out.emplace_back());
        }
    }

    // Called after the last field: the first error, or TrailingBytes if bytes are left over.
    std::expected<void, DecodeError> finish() const {
        if (error_) {
            return std::unexpected{*error_};
        }
        if (!bytes_.at_end()) {
            return std::unexpected{DecodeError::TrailingBytes};
        }
        return {};
    }

private:
    // A missing value means the field ran past the end of the payload.
    template <typename T>
    std::optional<T> read(std::optional<T> value) {
        if (error_) {
            return std::nullopt;
        }
        if (!value) {
            fail(DecodeError::Truncated);
        }
        return value;
    }

    template <typename T>
    void store(std::optional<T> value, T& out) {
        if (const auto v = read(value)) {
            out = *v;
        }
    }

    void fail(DecodeError error) {
        if (!error_) {
            error_ = error;
        }
    }

    ByteReader bytes_;
    std::optional<DecodeError> error_;
};

// The fields of each message in wire order, PROTOCOL.md section 3: this is the only place that
// knows the order. Io is a FieldWriter (with a const message) or a FieldReader, so encoding and
// decoding read the same list and cannot disagree. Requests start with client_pid (section 2).
template <typename Io, typename Message>
void fields(Io& io, Message& m) {
    using T = std::remove_const_t<Message>;
    // Requests
    if constexpr (std::is_same_v<T, CreateRequest> || std::is_same_v<T, ProduceOpenRequest>) {
        io.field(m.client_pid);
        io.field(m.topic);
    } else if constexpr (std::is_same_v<T, ListRequest>) {
        io.field(m.client_pid);
    } else if constexpr (std::is_same_v<T, InfoRequest> || std::is_same_v<T, ReadyRequest>
                         || std::is_same_v<T, DisconnectRequest>) {
        io.field(m.client_pid);
        io.field(m.subscriber);
    } else if constexpr (std::is_same_v<T, ProduceRequest>) {
        io.field(m.client_pid);
        io.field(m.topic);
        io.field(m.key);
        io.field(m.value);
    } else if constexpr (std::is_same_v<T, SubscribeRequest>) {
        io.field(m.client_pid);
        io.field(m.topic);
        io.field(m.subscriber);
        io.field(m.prefix);
        io.field(m.offset); // has_offset + offset
    } else if constexpr (std::is_same_v<T, CommitRequest>) {
        io.field(m.client_pid);
        io.field(m.subscriber);
        io.field(m.next_offset);
    // Replies
    } else if constexpr (std::is_same_v<T, OkReply>) {
    } else if constexpr (std::is_same_v<T, ErrReply>) {
        io.field(m.code);
        io.field(m.message);
    } else if constexpr (std::is_same_v<T, TopicsReply>) {
        io.field(m.topics); // count + names
    } else if constexpr (std::is_same_v<T, ClientInfoReply>) {
        io.field(m.subscriber);
        io.field(m.topic);
        io.field(m.offset);
        io.field(m.prefix);
        io.field(m.ipc);
    // Deliveries
    } else if constexpr (std::is_same_v<T, DeliverMessage>) {
        io.field(m.offset);
        io.field(m.key);
        io.field(m.value);
    } else if constexpr (std::is_same_v<T, ShutdownMessage>) {
    } else {
        static_assert(false, "fields() has no entry for this message type");
    }
}

template <typename Message>
std::expected<std::vector<std::byte>, EncodeError> encode_message(const Message& message) {
    FieldWriter payload;
    fields(payload, message);
    if (!payload.ok()) {
        return std::unexpected{EncodeError::TooLarge};
    }
    auto frame = encode_frame(Message::type, payload.bytes());
    if (!frame) {
        return std::unexpected{EncodeError::TooLarge};
    }
    return std::move(*frame);
}

template <typename Message>
std::expected<Message, DecodeError> decode_payload(std::span<const std::byte> payload) {
    Message message;
    FieldReader reader{payload};
    fields(reader, message);
    if (const auto done = reader.finish(); !done) {
        return std::unexpected{done.error()};
    }
    return message;
}

struct Payload {
    MessageType type;
    std::span<const std::byte> bytes;
};

// The checks every channel shares: a valid header, and a buffer exactly as long as len says.
std::expected<Payload, DecodeError> split_frame(std::span<const std::byte> frame) {
    const auto header = decode_frame_header(frame);
    if (!header) {
        return std::unexpected{DecodeError::BadHeader};
    }
    if (frame.size() != kLenFieldSize + header->len) {
        return std::unexpected{DecodeError::SizeMismatch};
    }
    return Payload{.type = header->type, .bytes = frame.subspan(kFrameHeaderSize)};
}

} // namespace

// A whole frame, header included, ready for Fifo::write_frame.
export [[nodiscard]] std::expected<std::vector<std::byte>, EncodeError> encode(const Request& request) {
    return std::visit([](const auto& message) { return encode_message(message); }, request);
}

export [[nodiscard]] std::expected<std::vector<std::byte>, EncodeError> encode(const Reply& reply) {
    return std::visit([](const auto& message) { return encode_message(message); }, reply);
}

export [[nodiscard]] std::expected<std::vector<std::byte>, EncodeError> encode(const Delivery& delivery) {
    return std::visit([](const auto& message) { return encode_message(message); }, delivery);
}

// The decoders take a whole frame, as Fifo::read_frame returns it. Each switch lists the types
// of one channel; any other type is WrongChannel. PRODUCE with a record over kMaxRecordSize is
// decoded: the server answers it with ERR TOO_LARGE, not BAD_REQUEST.
export [[nodiscard]] std::expected<Request, DecodeError> decode_request(std::span<const std::byte> frame) {
    const auto payload = split_frame(frame);
    if (!payload) {
        return std::unexpected{payload.error()};
    }
    switch (payload->type) {
    case MessageType::Create: return decode_payload<CreateRequest>(payload->bytes);
    case MessageType::List: return decode_payload<ListRequest>(payload->bytes);
    case MessageType::Info: return decode_payload<InfoRequest>(payload->bytes);
    case MessageType::ProduceOpen: return decode_payload<ProduceOpenRequest>(payload->bytes);
    case MessageType::Produce: return decode_payload<ProduceRequest>(payload->bytes);
    case MessageType::Subscribe: return decode_payload<SubscribeRequest>(payload->bytes);
    case MessageType::Ready: return decode_payload<ReadyRequest>(payload->bytes);
    case MessageType::Commit: return decode_payload<CommitRequest>(payload->bytes);
    case MessageType::Disconnect: return decode_payload<DisconnectRequest>(payload->bytes);
    default: return std::unexpected{DecodeError::WrongChannel};
    }
}

export [[nodiscard]] std::expected<Reply, DecodeError> decode_reply(std::span<const std::byte> frame) {
    const auto payload = split_frame(frame);
    if (!payload) {
        return std::unexpected{payload.error()};
    }
    switch (payload->type) {
    case MessageType::Ok: return decode_payload<OkReply>(payload->bytes);
    case MessageType::Err: return decode_payload<ErrReply>(payload->bytes);
    case MessageType::Topics: return decode_payload<TopicsReply>(payload->bytes);
    case MessageType::ClientInfo: return decode_payload<ClientInfoReply>(payload->bytes);
    default: return std::unexpected{DecodeError::WrongChannel};
    }
}

export [[nodiscard]] std::expected<Delivery, DecodeError> decode_delivery(std::span<const std::byte> frame) {
    const auto payload = split_frame(frame);
    if (!payload) {
        return std::unexpected{payload.error()};
    }
    switch (payload->type) {
    case MessageType::Deliver: return decode_payload<DeliverMessage>(payload->bytes);
    case MessageType::Shutdown: return decode_payload<ShutdownMessage>(payload->bytes);
    default: return std::unexpected{DecodeError::WrongChannel};
    }
}
