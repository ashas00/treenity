#include <gtest/gtest.h>

import std;
import protocol_types;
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

    const auto message = log.read(0);
    ASSERT_TRUE(message.has_value());
    EXPECT_EQ(message->offset, 0u);
    EXPECT_EQ(message->key, key);
    EXPECT_EQ(message->value, bytes("value"));
    EXPECT_FALSE(log.read(1).has_value());
}

// Without the lock, two threads could read the same size() and get the same offset, or a
// push_back could run while another reallocates the vector.
TEST(TopicLogTest, ConcurrentAppendsGiveUniqueOffsetsWithNoGaps) {
    TopicLog log{"orders"};
    constexpr std::size_t kThreads = 8;
    constexpr std::size_t kAppendsPerThread = 1000;

    // One vector per thread, so the test itself needs no lock to collect the offsets.
    std::vector<std::vector<std::uint32_t>> offsets(kThreads);
    {
        std::vector<std::jthread> threads;
        for (std::size_t t = 0; t < kThreads; ++t) {
            threads.emplace_back([&log, &mine = offsets[t]] {
                for (std::size_t i = 0; i < kAppendsPerThread; ++i) {
                    mine.push_back(log.append({}, {}));
                }
            });
        }
    }  // jthread joins in its destructor: every thread has finished here.

    std::vector<std::uint32_t> all;
    for (const auto& mine : offsets) {
        all.insert(all.end(), mine.begin(), mine.end());
    }
    std::ranges::sort(all);
    ASSERT_EQ(all.size(), kThreads * kAppendsPerThread);
    for (std::size_t i = 0; i < all.size(); ++i) {
        ASSERT_EQ(all[i], i);
    }
    EXPECT_EQ(log.size(), kThreads * kAppendsPerThread);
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
    TopicLog* first = *registry.create("first");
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
