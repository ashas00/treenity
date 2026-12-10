#include <gtest/gtest.h>

import std;
import byte_writer;
import protocol_constants;

namespace {

// gtest prints std::uint8_t values readably on failure, std::byte only as raw memory.
std::vector<std::uint8_t> written(const ByteWriter& writer) {
    std::vector<std::uint8_t> result;
    for (std::byte byte : writer.bytes()) {
        result.push_back(std::to_integer<std::uint8_t>(byte));
    }
    return result;
}

}  // namespace

TEST(ByteWriter, PutU8) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_u8(0xAB));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0xAB}));
}

TEST(ByteWriter, PutU16IsLittleEndian) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_u16(0x0102));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x02, 0x01}));
}

TEST(ByteWriter, PutU32IsLittleEndian) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_u32(0x01020304));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x04, 0x03, 0x02, 0x01}));
}

TEST(ByteWriter, PutStrHasLengthPrefixAndNoTerminatingZero) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_str("abc"));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x03, 0x00, 'a', 'b', 'c'}));
}

TEST(ByteWriter, PutEmptyStrWritesOnlyLength) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_str(""));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x00, 0x00}));
}

TEST(ByteWriter, PutBytesHasLengthPrefix) {
    ByteWriter writer;
    const std::array data{std::byte{0x00}, std::byte{0xFF}};
    EXPECT_TRUE(writer.put_bytes(data));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x02, 0x00, 0x00, 0xFF}));
}

TEST(ByteWriter, AppendsFieldsInOrder) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_u8(0x07));
    EXPECT_TRUE(writer.put_str("a"));
    EXPECT_TRUE(writer.put_u16(0x0A0B));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x07, 0x01, 0x00, 'a', 0x0B, 0x0A}));
}

TEST(ByteWriter, FillsExactlyOneFrame) {
    ByteWriter writer;
    const std::vector<std::byte> data(kMaxFrameSize - kStrLenFieldSize);
    EXPECT_TRUE(writer.put_bytes(data));
    EXPECT_EQ(writer.bytes().size(), kMaxFrameSize);

    EXPECT_FALSE(writer.put_u8(0x01));
    EXPECT_EQ(writer.bytes().size(), kMaxFrameSize);
}

TEST(ByteWriter, RejectsFieldPastFrameEndWithoutTruncating) {
    ByteWriter writer;
    EXPECT_TRUE(writer.put_u32(0x01020304));
    const std::vector<std::byte> data(kMaxFrameSize);
    EXPECT_FALSE(writer.put_bytes(data));
    EXPECT_EQ(written(writer), (std::vector<std::uint8_t>{0x04, 0x03, 0x02, 0x01}));
}

TEST(ByteWriter, RejectsStrLongerThanU16Length) {
    ByteWriter writer;
    const std::string text(std::numeric_limits<std::uint16_t>::max() + 1, 'x');
    EXPECT_FALSE(writer.put_str(text));
    EXPECT_TRUE(writer.bytes().empty());
}
