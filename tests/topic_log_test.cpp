#include <gtest/gtest.h>

import std;
import topic_log;

namespace {

std::vector<std::byte> bytes(std::string_view text) {
    std::vector<std::byte> result;
    for (const char c : text) {
        result.push_back(static_cast<std::byte>(c));
    }
    return result;
}

}  // namespace

TEST(TopicLogTest, OffsetsStartAtZeroAndIncreaseByOne) {
    TopicLog log{"orders"};
    EXPECT_EQ(log.append(bytes("a"), bytes("1")), 0u);
    EXPECT_EQ(log.append(bytes("b"), bytes("2")), 1u);
    EXPECT_EQ(log.size(), 2u);
}

// 0x00 ends a C string and 0x0a ends a line: code that treats a key as text would cut it there.
TEST(TopicLogTest, MessagesReadBackUnchangedBinaryKeysIncluded) {
    TopicLog log{"orders"};
    const std::vector<std::byte> key{std::byte{0x00}, std::byte{0xff}, std::byte{0x0a}};
    (void)log.append(key, bytes("value"));

    const Message* message = log.read(0);
    ASSERT_NE(message, nullptr);
    EXPECT_EQ(message->offset, 0u);
    EXPECT_EQ(message->key, key);
    EXPECT_EQ(message->value, bytes("value"));
    EXPECT_EQ(log.read(1), nullptr);
}
