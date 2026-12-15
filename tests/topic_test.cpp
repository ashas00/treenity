#include <gtest/gtest.h>

import std;
import protocol_types;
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

TEST(TopicRegistryTest, CreatingAnExistingTopicFails) {
    TopicRegistry registry;
    ASSERT_TRUE(registry.create("orders").has_value());

    const auto again = registry.create("orders");
    ASSERT_FALSE(again.has_value());
    EXPECT_EQ(again.error(), ErrorType::TopicExists);
    EXPECT_EQ(registry.names().size(), 1u);
}

TEST(TopicRegistryTest, FindReturnsTheCreatedTopic) {
    TopicRegistry registry;
    const auto created = registry.create("orders");
    ASSERT_TRUE(created.has_value());

    EXPECT_EQ(registry.find("orders"), *created);
    EXPECT_EQ(registry.find("missing"), nullptr);
}

// A pointer from create() must survive later creates, which grow the vector.
TEST(TopicRegistryTest, TopicsStayInPlaceWhenMoreAreCreated) {
    TopicRegistry registry;
    Topic* first = *registry.create("first");
    for (int i = 0; i < 100; ++i) {
        (void)registry.create("topic" + std::to_string(i));
    }
    EXPECT_EQ(registry.find("first"), first);
    EXPECT_EQ(first->name(), "first");
}

// Three names, not alphabetical: two could be in the right order by chance.
TEST(TopicRegistryTest, NamesKeepCreationOrder) {
    TopicRegistry registry;
    (void)registry.create("user_events");
    (void)registry.create("orders");
    (void)registry.create("alpha");
    EXPECT_EQ(registry.names(), (std::vector<std::string>{"user_events", "orders", "alpha"}));
}

TEST(TopicRegistryTest, NamesOfAnEmptyRegistryIsEmpty) {
    const TopicRegistry registry;
    EXPECT_TRUE(registry.names().empty());
}
