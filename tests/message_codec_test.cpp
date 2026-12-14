#include <gtest/gtest.h>

import std;
import delivery_messages;
import frame_codec;
import message_codec;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_messages;

namespace {

// Byte vectors written by hand: numbers are bytes, chars are their ASCII code.
std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    for (const int value : values) {
        out.push_back(static_cast<std::byte>(value));
    }
    return out;
}

// A frame with this type and payload, valid or not, for the malformed cases.
std::vector<std::byte> frame(MessageType type, const std::vector<std::byte>& payload) {
    return encode_frame(type, payload).value();
}

// The payload of an encoded frame, to build a broken copy of it.
std::vector<std::byte> payload_of(const std::vector<std::byte>& whole) {
    return {whole.begin() + kFrameHeaderSize, whole.end()};
}

// Binary data with a zero byte and every bit set, which text handling would break.
const std::vector<std::byte> binary = bytes({0x00, 0xff, 'k', 0x0a});

} // namespace

// --- round trips --------------------------------------------------------------------------------

TEST(MessageCodec, RequestsRoundTrip) {
    const std::vector<Request> requests{
        CreateRequest{.client_pid = 1, .topic = "user_events"},
        ListRequest{.client_pid = 2},
        InfoRequest{.client_pid = 3, .subscriber = "client0"},
        ProduceOpenRequest{.client_pid = 4, .topic = "orders"},
        ProduceRequest{.client_pid = 5, .topic = "orders", .key = binary, .value = binary},
        SubscribeRequest{.client_pid = 6, .topic = "t", .subscriber = "c", .prefix = "user.",
                         .offset = 7},
        SubscribeRequest{.client_pid = 6, .topic = "t", .subscriber = "c", .prefix = "",
                         .offset = std::nullopt},
        ReadyRequest{.client_pid = 8, .subscriber = "client0"},
        CommitRequest{.client_pid = 9, .subscriber = "client0", .next_offset = 10},
        DisconnectRequest{.client_pid = 0xffffffff, .subscriber = "client0"},
    };
    for (const Request& request : requests) {
        const auto encoded = encode(request);
        ASSERT_TRUE(encoded.has_value());
        EXPECT_EQ(decode_request(*encoded), request);
    }
}

TEST(MessageCodec, RepliesRoundTrip) {
    const std::vector<Reply> replies{
        OkReply{},
        ErrReply{.code = ErrorType::TopicExists, .message = "topic exists"},
        ErrReply{.code = ErrorType::BadRequest, .message = ""},
        TopicsReply{.topics = {"user_events", "orders"}},
        TopicsReply{.topics = {}},
        ClientInfoReply{.subscriber = "client0", .topic = "user_events", .offset = 4,
                        .prefix = "user.create", .ipc = "/tmp/operator.server.1337.client0"},
    };
    for (const Reply& reply : replies) {
        const auto encoded = encode(reply);
        ASSERT_TRUE(encoded.has_value());
        EXPECT_EQ(decode_reply(*encoded), reply);
    }
}

TEST(MessageCodec, DeliveriesRoundTrip) {
    const std::vector<Delivery> deliveries{
        DeliverMessage{.offset = 3, .key = binary, .value = binary},
        DeliverMessage{.offset = 0, .key = {}, .value = {}},
        ShutdownMessage{},
    };
    for (const Delivery& delivery : deliveries) {
        const auto encoded = encode(delivery);
        ASSERT_TRUE(encoded.has_value());
        EXPECT_EQ(decode_delivery(*encoded), delivery);
    }
}

// --- byte layout, written by hand from PROTOCOL.md ------------------------------------------------

TEST(MessageCodec, SubscribeWithOffsetLayout) {
    const auto expected = bytes({
        0x13, 0, 0, 0,     // len = 19: type + 18 bytes of payload
        0x06,              // SUBSCRIBE
        7, 0, 0, 0,        // client_pid
        1, 0, 't',         // topic
        2, 0, 'c', '0',    // subscriber
        0, 0,              // prefix: empty = all messages
        1,                 // has_offset
        5, 0, 0, 0,        // offset
    });
    const SubscribeRequest request{
        .client_pid = 7, .topic = "t", .subscriber = "c0", .prefix = "", .offset = 5};

    EXPECT_EQ(encode(request), expected);
    EXPECT_EQ(decode_request(expected), Request{request});
}

TEST(MessageCodec, SubscribeWithoutOffsetLayout) {
    const auto expected = bytes({
        0x14, 0, 0, 0,     // len = 20
        0x06,              // SUBSCRIBE
        7, 0, 0, 0,        // client_pid
        1, 0, 't',         // topic
        2, 0, 'c', '0',    // subscriber
        1, 0, 'u',         // prefix
        0,                 // has_offset: no --offset
        0, 0, 0, 0,        // offset, sent as 0
    });
    const SubscribeRequest request{
        .client_pid = 7, .topic = "t", .subscriber = "c0", .prefix = "u", .offset = std::nullopt};

    EXPECT_EQ(encode(request), expected);
    EXPECT_EQ(decode_request(expected), Request{request});
}

// has_offset = 0 means the offset field is ignored, whatever it holds.
TEST(MessageCodec, SubscribeIgnoresOffsetWithoutHasOffset) {
    const auto frame = bytes({0x14, 0, 0, 0, 0x06, 7, 0, 0, 0, 1, 0, 't', 2, 0, 'c', '0', 1, 0, 'u',
                              0, 9, 9, 9, 9});
    const auto decoded = decode_request(frame);

    ASSERT_TRUE(decoded.has_value());
    EXPECT_FALSE(std::get<SubscribeRequest>(*decoded).offset.has_value());
}

TEST(MessageCodec, ClientInfoLayout) {
    const auto expected = bytes({
        0x13, 0, 0, 0,     // len = 19
        0x84,              // CLIENT_INFO
        2, 0, 'c', '0',    // subscriber
        1, 0, 't',         // topic
        4, 0, 0, 0,        // offset
        1, 0, 'u',         // prefix
        2, 0, '/', 'x',    // ipc
    });
    const ClientInfoReply reply{
        .subscriber = "c0", .topic = "t", .offset = 4, .prefix = "u", .ipc = "/x"};

    EXPECT_EQ(encode(reply), expected);
    EXPECT_EQ(decode_reply(expected), Reply{reply});
}

TEST(MessageCodec, TopicsLayout) {
    const auto expected = bytes({
        0x0a, 0, 0, 0,     // len = 10
        0x83,              // TOPICS
        2, 0,              // count
        1, 0, 'a',         // topic
        2, 0, 'b', 'c',    // topic
    });
    const TopicsReply reply{.topics = {"a", "bc"}};

    EXPECT_EQ(encode(reply), expected);
    EXPECT_EQ(decode_reply(expected), Reply{reply});
}

// --- encoding limits -----------------------------------------------------------------------------

TEST(MessageCodec, EncodeRejectsFrameOverLimit) {
    const ProduceRequest request{.client_pid = 1, .topic = "t", .key = {},
                                 .value = std::vector<std::byte>(kMaxFrameSize)};
    EXPECT_EQ(encode(request), std::unexpected{EncodeError::TooLarge});
}

// About 120 names of 32 characters fit in a frame (PROTOCOL.md section 6): 200 do not, and the
// list is refused, not cut short.
TEST(MessageCodec, EncodeRejectsTopicsOverLimit) {
    const TopicsReply reply{.topics = std::vector<std::string>(200, std::string(kMaxNameLength, 'x'))};
    EXPECT_EQ(encode(reply), std::unexpected{EncodeError::TooLarge});
}

// The server answers this with ERR TOO_LARGE, so it must decode: it is not a BAD_REQUEST.
TEST(MessageCodec, ProduceOverRecordLimitDecodes) {
    const ProduceRequest request{.client_pid = 1, .topic = "t", .key = {},
                                 .value = std::vector<std::byte>(kMaxRecordSize + 1)};
    const auto encoded = encode(request);

    ASSERT_TRUE(encoded.has_value());
    EXPECT_EQ(decode_request(*encoded), Request{request});
}

// --- malformed frames ----------------------------------------------------------------------------

TEST(MessageCodec, RejectsBadHeader) {
    EXPECT_EQ(decode_request(bytes({1, 0, 0})), std::unexpected{DecodeError::BadHeader});
    EXPECT_EQ(decode_request(bytes({1, 0, 0, 0, 0x42})), std::unexpected{DecodeError::BadHeader});
}

TEST(MessageCodec, RejectsBufferNotMatchingLen) {
    auto longer = encode(ListRequest{.client_pid = 1}).value();
    longer.push_back(std::byte{0});
    EXPECT_EQ(decode_request(longer), std::unexpected{DecodeError::SizeMismatch});

    auto shorter = encode(ListRequest{.client_pid = 1}).value();
    shorter.pop_back();
    EXPECT_EQ(decode_request(shorter), std::unexpected{DecodeError::SizeMismatch});
}

TEST(MessageCodec, RejectsTypeOfAnotherChannel) {
    const auto reply = encode(OkReply{}).value();
    const auto request = encode(ListRequest{.client_pid = 1}).value();
    const auto delivery = encode(ShutdownMessage{}).value();

    EXPECT_EQ(decode_request(reply), std::unexpected{DecodeError::WrongChannel});
    EXPECT_EQ(decode_reply(delivery), std::unexpected{DecodeError::WrongChannel});
    EXPECT_EQ(decode_delivery(request), std::unexpected{DecodeError::WrongChannel});
}

// The frame is consistent (len matches), but the payload ends inside a field.
TEST(MessageCodec, RejectsTruncatedPayload) {
    auto create = payload_of(encode(CreateRequest{.client_pid = 1, .topic = "abc"}).value());
    create.pop_back();
    EXPECT_EQ(decode_request(frame(MessageType::Create, create)),
              std::unexpected{DecodeError::Truncated});

    EXPECT_EQ(decode_request(frame(MessageType::List, bytes({1, 0}))),
              std::unexpected{DecodeError::Truncated});

    // TOPICS announces 3 names and carries 1.
    EXPECT_EQ(decode_reply(frame(MessageType::Topics, bytes({3, 0, 1, 0, 'a'}))),
              std::unexpected{DecodeError::Truncated});
}

TEST(MessageCodec, RejectsTrailingBytes) {
    auto list = payload_of(encode(ListRequest{.client_pid = 1}).value());
    list.push_back(std::byte{0});
    EXPECT_EQ(decode_request(frame(MessageType::List, list)),
              std::unexpected{DecodeError::TrailingBytes});

    EXPECT_EQ(decode_delivery(frame(MessageType::Shutdown, bytes({0}))),
              std::unexpected{DecodeError::TrailingBytes});
}

TEST(MessageCodec, RejectsHasOffsetOtherThanZeroOrOne) {
    const auto payload = bytes({7, 0, 0, 0, 1, 0, 't', 2, 0, 'c', '0', 0, 0, 2, 5, 0, 0, 0});
    EXPECT_EQ(decode_request(frame(MessageType::Subscribe, payload)),
              std::unexpected{DecodeError::BadValue});
}

TEST(MessageCodec, RejectsUnknownErrorCode) {
    for (const int code : {0, 8, 0xff}) {
        EXPECT_EQ(decode_reply(frame(MessageType::Err, bytes({code, 0, 0}))),
                  std::unexpected{DecodeError::BadValue})
            << "code " << code;
    }
}

// Every known code decodes, so a new ErrorType that the range check misses shows up here.
TEST(MessageCodec, AcceptsEveryErrorCode) {
    for (int code = 1; code <= 7; ++code) {
        EXPECT_TRUE(decode_reply(frame(MessageType::Err, bytes({code, 0, 0}))).has_value())
            << "code " << code;
    }
}

// ByteReader returns views into the frame: the decoded message must own its text, because the
// frame buffer is reused for the next read.
TEST(MessageCodec, DecodedTextIsCopied) {
    auto encoded = encode(CreateRequest{.client_pid = 1, .topic = "abc"}).value();
    const auto decoded = decode_request(encoded);
    std::ranges::fill(encoded, std::byte{0});

    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(std::get<CreateRequest>(*decoded).topic, "abc");
}
