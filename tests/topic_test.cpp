#include <gtest/gtest.h>

import std;
import topic;

namespace {

std::vector<std::byte> bytes(std::string_view text) {
    std::vector<std::byte> result;
    for (const char c : text) {
        result.push_back(static_cast<std::byte>(c));
    }
    return result;
}

}  // namespace

// One producer's messages are stored in the order sent (subject VIII.5, M3 exit criterion).
TEST(TopicTest, AppendsGetConsecutiveOffsetsInSendOrder) {
    constexpr std::uint32_t kMessages = 1000;
    Topic topic{"orders"};
    for (std::uint32_t i = 0; i < kMessages; ++i) {
        topic.append(bytes("key"), bytes(std::to_string(i)));
    }
    topic.stop();

    ASSERT_EQ(topic.log().size(), kMessages);
    for (std::uint32_t i = 0; i < kMessages; ++i) {
        const auto message = topic.log().read(i);
        ASSERT_TRUE(message.has_value());
        EXPECT_EQ(message->offset, i);
        EXPECT_EQ(message->value, bytes(std::to_string(i)));
    }
}

TEST(TopicTest, StopTwiceIsFine) {
    Topic topic{"orders"};
    topic.append(bytes("key"), bytes("value"));
    topic.stop();
    topic.stop();
    EXPECT_EQ(topic.log().size(), 1u);
}

// Without stop() the destructor must still end the thread; a thread left running would make
// std::thread's destructor call std::terminate, and a missing stop command would hang here.
TEST(TopicTest, DestroyingARunningTopicStopsItsThread) {
    {
        Topic topic{"orders"};
        topic.append(bytes("key"), bytes("value"));
    }
    SUCCEED();
}
