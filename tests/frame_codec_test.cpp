#include <gtest/gtest.h>

import std;
import frame_codec;
import protocol_constants;
import protocol_types;

namespace {

std::vector<std::byte> bytes_of(std::initializer_list<std::uint8_t> values) {
    std::vector<std::byte> result;
    for (std::uint8_t value : values) {
        result.push_back(std::byte{value});
    }
    return result;
}

// gtest prints std::uint8_t values readably on failure, std::byte only as raw memory.
std::vector<std::uint8_t> values_of(std::span<const std::byte> data) {
    std::vector<std::uint8_t> result;
    for (std::byte byte : data) {
        result.push_back(std::to_integer<std::uint8_t>(byte));
    }
    return result;
}

}  // namespace

TEST(FrameCodec, OkFrameBytes) {
    const auto frame = encode_frame(MessageType::Ok, {});
    ASSERT_TRUE(frame);
    EXPECT_EQ(values_of(*frame), (std::vector<std::uint8_t>{0x01, 0x00, 0x00, 0x00, 0x81}));
}

TEST(FrameCodec, LenCountsTypeAndPayload) {
    const auto payload = bytes_of({0xAA, 0xBB, 0xCC});
    const auto frame = encode_frame(MessageType::Create, payload);
    ASSERT_TRUE(frame);
    EXPECT_EQ(values_of(*frame),
              (std::vector<std::uint8_t>{0x04, 0x00, 0x00, 0x00, 0x01, 0xAA, 0xBB, 0xCC}));
}

TEST(FrameCodec, HeaderRoundTrip) {
    const auto payload = bytes_of({0x01, 0x02});
    const auto frame = encode_frame(MessageType::Deliver, payload);
    ASSERT_TRUE(frame);
    const auto header = decode_frame_header(*frame);
    ASSERT_TRUE(header);
    EXPECT_EQ(*header, (FrameHeader{3, MessageType::Deliver}));
    EXPECT_EQ(header->payload_size(), payload.size());
}

TEST(FrameCodec, EncodesTheLargestPayload) {
    const std::vector<std::byte> payload(kMaxPayloadSize);
    const auto frame = encode_frame(MessageType::Produce, payload);
    ASSERT_TRUE(frame);
    EXPECT_EQ(frame->size(), kMaxFrameSize);
    const auto header = decode_frame_header(*frame);
    ASSERT_TRUE(header);
    EXPECT_EQ(header->payload_size(), kMaxPayloadSize);
}

TEST(FrameCodec, RejectsOversizedPayload) {
    const std::vector<std::byte> payload(kMaxPayloadSize + 1);
    EXPECT_FALSE(encode_frame(MessageType::Produce, payload));
}

TEST(FrameCodec, RejectsHeaderShorterThanFiveBytes) {
    EXPECT_FALSE(decode_frame_header({}));
    EXPECT_FALSE(decode_frame_header(bytes_of({0x01, 0x00, 0x00, 0x00})));
}

TEST(FrameCodec, RejectsZeroLen) {
    EXPECT_FALSE(decode_frame_header(bytes_of({0x00, 0x00, 0x00, 0x00, 0x81})));
}

TEST(FrameCodec, AcceptsLenOfAFullFrame) {
    // len = 4092: 4 + 4092 = 4096 bytes
    const auto header = decode_frame_header(bytes_of({0xFC, 0x0F, 0x00, 0x00, 0x05}));
    ASSERT_TRUE(header);
    EXPECT_EQ(header->len, kMaxFrameSize - kLenFieldSize);
}

TEST(FrameCodec, RejectsLenPastFrameSize) {
    // len = 4093: 4 + 4093 = 4097 bytes
    EXPECT_FALSE(decode_frame_header(bytes_of({0xFD, 0x0F, 0x00, 0x00, 0x05})));
    EXPECT_FALSE(decode_frame_header(bytes_of({0xFF, 0xFF, 0xFF, 0xFF, 0x05})));
}

TEST(FrameCodec, RejectsUnknownType) {
    for (std::uint8_t code : std::initializer_list<std::uint8_t>{0x00, 0x0A, 0x80, 0x85, 0x8F, 0x92, 0xFF}) {
        EXPECT_FALSE(decode_frame_header(bytes_of({0x01, 0x00, 0x00, 0x00, code})))
            << "type 0x" << std::hex << int{code};
    }
}

TEST(FrameCodec, AcceptsEveryKnownType) {
    for (int code = 0; code <= 0xFF; ++code) {
        const auto header =
            decode_frame_header(bytes_of({0x01, 0x00, 0x00, 0x00, static_cast<std::uint8_t>(code)}));
        EXPECT_EQ(header.has_value(), is_known_message_type(static_cast<std::uint8_t>(code)))
            << "type 0x" << std::hex << code;
    }
}

TEST(FrameCodec, MessageClasses) {
    for (auto type : {MessageType::Create, MessageType::List, MessageType::Info,
                      MessageType::ProduceOpen, MessageType::Produce, MessageType::Subscribe,
                      MessageType::Ready, MessageType::Commit, MessageType::Disconnect}) {
        EXPECT_TRUE(is_request(type));
        EXPECT_FALSE(is_reply(type));
        EXPECT_FALSE(is_delivery(type));
    }
    for (auto type : {MessageType::Ok, MessageType::Err, MessageType::Topics,
                      MessageType::ClientInfo}) {
        EXPECT_FALSE(is_request(type));
        EXPECT_TRUE(is_reply(type));
        EXPECT_FALSE(is_delivery(type));
    }
    for (auto type : {MessageType::Deliver, MessageType::Shutdown}) {
        EXPECT_FALSE(is_request(type));
        EXPECT_FALSE(is_reply(type));
        EXPECT_TRUE(is_delivery(type));
    }
}

TEST(FrameCodec, CountsFifteenKnownTypes) {
    int known = 0;
    for (int code = 0; code <= 0xFF; ++code) {
        known += is_known_message_type(static_cast<std::uint8_t>(code)) ? 1 : 0;
    }
    EXPECT_EQ(known, 15);
}
