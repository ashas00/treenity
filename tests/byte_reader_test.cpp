#include <gtest/gtest.h>

import std;
import byte_reader;
import byte_writer;
import protocol_constants;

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

TEST(ByteReader, GetU8) {
    const auto buffer = bytes_of({0xAB});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_u8(), 0xAB);
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, GetU16IsLittleEndian) {
    const auto buffer = bytes_of({0x02, 0x01});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_u16(), 0x0102);
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, GetU32IsLittleEndian) {
    const auto buffer = bytes_of({0x04, 0x03, 0x02, 0x01});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_u32(), 0x01020304u);
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, GetU32WithHighBitsSet) {
    const auto buffer = bytes_of({0xFF, 0xFE, 0xFD, 0xFC});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_u32(), 0xFCFDFEFFu);
}

TEST(ByteReader, GetStr) {
    const auto buffer = bytes_of({0x03, 0x00, 'a', 'b', 'c'});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_str(), "abc");
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, GetEmptyStr) {
    const auto buffer = bytes_of({0x00, 0x00});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_str(), "");
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, GetBytes) {
    const auto buffer = bytes_of({0x02, 0x00, 0x00, 0xFF});
    ByteReader reader{buffer};
    const auto data = reader.get_bytes();
    ASSERT_TRUE(data);
    EXPECT_EQ(values_of(*data), (std::vector<std::uint8_t>{0x00, 0xFF}));
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, ReadsFieldsInOrder) {
    const auto buffer = bytes_of({0x07, 0x01, 0x00, 'a', 0x0B, 0x0A});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_u8(), 0x07);
    EXPECT_EQ(reader.remaining(), 5u);
    EXPECT_EQ(reader.get_str(), "a");
    EXPECT_EQ(reader.get_u16(), 0x0A0B);
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, RoundTripWithByteWriter) {
    const std::array key{std::byte{0x00}, std::byte{0x80}, std::byte{0xFF}};
    ByteWriter writer;
    ASSERT_TRUE(writer.put_u8(0xFE));
    ASSERT_TRUE(writer.put_u16(0xBEEF));
    ASSERT_TRUE(writer.put_u32(0xDEADBEEF));
    ASSERT_TRUE(writer.put_str("topic"));
    ASSERT_TRUE(writer.put_str(""));
    ASSERT_TRUE(writer.put_bytes(key));
    ASSERT_TRUE(writer.put_bytes({}));

    ByteReader reader{writer.bytes()};
    EXPECT_EQ(reader.get_u8(), 0xFE);
    EXPECT_EQ(reader.get_u16(), 0xBEEF);
    EXPECT_EQ(reader.get_u32(), 0xDEADBEEFu);
    EXPECT_EQ(reader.get_str(), "topic");
    EXPECT_EQ(reader.get_str(), "");
    const auto data = reader.get_bytes();
    ASSERT_TRUE(data);
    EXPECT_EQ(values_of(*data), values_of(key));
    const auto empty = reader.get_bytes();
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->empty());
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, RoundTripOfAFullFrame) {
    const std::vector<std::byte> data(kMaxFrameSize - kStrLenFieldSize, std::byte{0x5A});
    ByteWriter writer;
    ASSERT_TRUE(writer.put_bytes(data));

    ByteReader reader{writer.bytes()};
    const auto read = reader.get_bytes();
    ASSERT_TRUE(read);
    EXPECT_EQ(read->size(), data.size());
    EXPECT_TRUE(reader.at_end());
}

TEST(ByteReader, EmptyBufferFailsEveryGetter) {
    ByteReader reader{std::span<const std::byte>{}};
    EXPECT_TRUE(reader.at_end());
    EXPECT_FALSE(reader.get_u8());
    EXPECT_FALSE(reader.get_u16());
    EXPECT_FALSE(reader.get_u32());
    EXPECT_FALSE(reader.get_str());
    EXPECT_FALSE(reader.get_bytes());
}

TEST(ByteReader, TruncatedU32FailsAndKeepsPosition) {
    const auto buffer = bytes_of({0x01, 0x02, 0x03});
    ByteReader reader{buffer};
    EXPECT_FALSE(reader.get_u32());
    EXPECT_EQ(reader.remaining(), 3u);
    EXPECT_EQ(reader.get_u16(), 0x0201);
}

TEST(ByteReader, StrLengthLongerThanDataFailsAndKeepsPosition) {
    const auto buffer = bytes_of({0x04, 0x00, 'a', 'b', 'c'});
    ByteReader reader{buffer};
    EXPECT_FALSE(reader.get_str());
    EXPECT_EQ(reader.remaining(), 5u);
    EXPECT_EQ(reader.get_u16(), 0x0004);
}

TEST(ByteReader, TruncatedLengthPrefixFails) {
    const auto buffer = bytes_of({0x01});
    ByteReader reader{buffer};
    EXPECT_FALSE(reader.get_bytes());
    EXPECT_EQ(reader.remaining(), 1u);
}

TEST(ByteReader, MaximumLengthPrefixDoesNotReadPastEnd) {
    const auto buffer = bytes_of({0xFF, 0xFF, 'x'});
    ByteReader reader{buffer};
    EXPECT_FALSE(reader.get_bytes());
    EXPECT_EQ(reader.remaining(), 3u);
}

TEST(ByteReader, TrailingBytesAreVisible) {
    const auto buffer = bytes_of({0x01, 0x02});
    ByteReader reader{buffer};
    EXPECT_EQ(reader.get_u8(), 0x01);
    EXPECT_FALSE(reader.at_end());
    EXPECT_EQ(reader.remaining(), 1u);
}

TEST(ByteReader, StrViewPointsIntoTheBuffer) {
    const auto buffer = bytes_of({0x02, 0x00, 'h', 'i'});
    ByteReader reader{buffer};
    const auto text = reader.get_str();
    ASSERT_TRUE(text);
    EXPECT_EQ(static_cast<const void*>(text->data()), static_cast<const void*>(buffer.data() + 2));
}
