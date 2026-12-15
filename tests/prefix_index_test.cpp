#include <gtest/gtest.h>

import std;
import prefix_index;

namespace {

std::vector<std::byte> bytes(std::string_view text) {
    std::vector<std::byte> result;
    for (const char c : text) {
        result.push_back(static_cast<std::byte>(c));
    }
    return result;
}

using Names = std::vector<std::string>;

}  // namespace

TEST(PrefixIndexTest, EmptyIndexMatchesNothing) {
    const PrefixIndex index;
    EXPECT_EQ(index.match(bytes("user")), Names{});
    EXPECT_EQ(index.match(bytes("")), Names{});
    EXPECT_EQ(index.node_count(), 0u);
}

TEST(PrefixIndexTest, ExactKeyMatches) {
    PrefixIndex index;
    index.add(bytes("user"), "client0");
    EXPECT_EQ(index.match(bytes("user")), Names{"client0"});
}

TEST(PrefixIndexTest, LongerKeyMatches) {
    PrefixIndex index;
    index.add(bytes("user"), "client0");
    EXPECT_EQ(index.match(bytes("user.login")), Names{"client0"});
}

TEST(PrefixIndexTest, OtherKeyDoesNotMatch) {
    PrefixIndex index;
    index.add(bytes("user"), "client0");
    EXPECT_EQ(index.match(bytes("admin")), Names{});
    EXPECT_EQ(index.match(bytes("usex")), Names{});
}

TEST(PrefixIndexTest, KeyShorterThanPrefixDoesNotMatch) {
    PrefixIndex index;
    index.add(bytes("user.login"), "client0");
    EXPECT_EQ(index.match(bytes("user")), Names{});
}

// Subject VI.9: an empty prefix matches all messages, and such a subscriber is added directly.
TEST(PrefixIndexTest, EmptyPrefixMatchesEveryKey) {
    PrefixIndex index;
    index.add(bytes(""), "all");
    EXPECT_EQ(index.match(bytes("user.login")), Names{"all"});
    EXPECT_EQ(index.match(bytes("")), Names{"all"});
    EXPECT_EQ(index.node_count(), 0u);
}

TEST(PrefixIndexTest, SeveralSubscribersShareOnePrefix) {
    PrefixIndex index;
    index.add(bytes("user"), "a");
    index.add(bytes("user"), "b");
    EXPECT_EQ(index.match(bytes("user.x")), (Names{"a", "b"}));
    EXPECT_EQ(index.node_count(), 4u);
}

TEST(PrefixIndexTest, NestedPrefixesMatchFromShortestToLongest) {
    PrefixIndex index;
    index.add(bytes("user"), "long");
    index.add(bytes("u"), "short");
    index.add(bytes("us"), "middle");
    index.add(bytes(""), "all");
    EXPECT_EQ(index.match(bytes("user.x")), (Names{"all", "short", "middle", "long"}));
    EXPECT_EQ(index.match(bytes("use")), (Names{"all", "short", "middle"}));
}

// 0x00 ends a C string and 0xff is no valid UTF-8: neither may cut or break a `--raw` key.
TEST(PrefixIndexTest, BinaryPrefixesMatchByteForByte) {
    PrefixIndex index;
    const std::vector<std::byte> prefix{std::byte{0x00}, std::byte{0xff}};
    index.add(prefix, "raw");
    EXPECT_EQ(index.match(std::vector{std::byte{0x00}, std::byte{0xff}, std::byte{0x41}}),
              Names{"raw"});
    EXPECT_EQ(index.match(std::vector{std::byte{0x00}, std::byte{0xfe}}), Names{});
}

TEST(PrefixIndexTest, RemoveOfUnknownSubscriberChangesNothing) {
    PrefixIndex index;
    EXPECT_FALSE(index.remove(bytes("user"), "client0"));
    EXPECT_FALSE(index.remove(bytes(""), "client0"));

    index.add(bytes("user"), "client0");
    EXPECT_FALSE(index.remove(bytes("user"), "client1"));
    EXPECT_FALSE(index.remove(bytes("use"), "client0"));
    EXPECT_FALSE(index.remove(bytes("user.x"), "client0"));
    EXPECT_EQ(index.match(bytes("user")), Names{"client0"});
    EXPECT_EQ(index.node_count(), 4u);
}

TEST(PrefixIndexTest, RemoveOfLastSubscriberDeletesItsNodes) {
    PrefixIndex index;
    index.add(bytes("user"), "client0");
    EXPECT_TRUE(index.remove(bytes("user"), "client0"));
    EXPECT_EQ(index.match(bytes("user")), Names{});
    EXPECT_EQ(index.node_count(), 0u);
}

// Removing "us" frees no node: "u" still holds a subscriber, and "us" leads to "user".
TEST(PrefixIndexTest, RemoveKeepsNodesOtherPrefixesNeed) {
    PrefixIndex index;
    index.add(bytes("u"), "short");
    index.add(bytes("us"), "middle");
    index.add(bytes("user"), "long");
    index.add(bytes("user"), "other");

    EXPECT_TRUE(index.remove(bytes("us"), "middle"));
    EXPECT_EQ(index.match(bytes("user")), (Names{"short", "long", "other"}));
    EXPECT_EQ(index.node_count(), 4u);

    EXPECT_TRUE(index.remove(bytes("user"), "long"));
    EXPECT_EQ(index.node_count(), 4u);

    // Now "user" is empty: its nodes go up to "u", which still has a subscriber.
    EXPECT_TRUE(index.remove(bytes("user"), "other"));
    EXPECT_EQ(index.match(bytes("user")), Names{"short"});
    EXPECT_EQ(index.node_count(), 1u);
}

TEST(PrefixIndexTest, RemoveOfEmptyPrefixSubscriber) {
    PrefixIndex index;
    index.add(bytes(""), "all");
    index.add(bytes(""), "everything");
    EXPECT_TRUE(index.remove(bytes(""), "all"));
    EXPECT_EQ(index.match(bytes("user")), Names{"everything"});
}

// The prefixes "0" ... "9999": every prefix of one of them is in the set too, so the key "1234"
// matches "1", "12", "123" and "1234". One node per prefix, all freed again by remove().
TEST(PrefixIndexTest, LargeSetMatchesAndEmptiesAgain) {
    PrefixIndex index;
    constexpr int kCount = 10'000;
    for (int i = 0; i < kCount; ++i) {
        index.add(bytes(std::to_string(i)), "s" + std::to_string(i));
    }
    EXPECT_EQ(index.node_count(), static_cast<std::size_t>(kCount));
    EXPECT_EQ(index.match(bytes("1234.x")), (Names{"s1", "s12", "s123", "s1234"}));
    EXPECT_EQ(index.match(bytes("x")), Names{});

    for (int i = 0; i < kCount; ++i) {
        EXPECT_TRUE(index.remove(bytes(std::to_string(i)), "s" + std::to_string(i)));
    }
    EXPECT_EQ(index.node_count(), 0u);
    EXPECT_EQ(index.match(bytes("1234")), Names{});
}

// The example of subject VIII.3 with more subscribers on the topic, then some of them leaving.
TEST(PrefixIndexTest, MixedPrefixesGiveTheDeliveryList) {
    PrefixIndex index;
    index.add(bytes("user.create"), "client0");
    index.add(bytes(""), "audit");
    index.add(bytes("user"), "users");
    index.add(bytes("admin"), "admins");

    EXPECT_EQ(index.match(bytes("user.create")), (Names{"audit", "users", "client0"}));
    EXPECT_EQ(index.match(bytes("user.update")), (Names{"audit", "users"}));
    EXPECT_EQ(index.match(bytes("admin.login")), (Names{"audit", "admins"}));
    EXPECT_EQ(index.match(bytes("order")), Names{"audit"});

    EXPECT_TRUE(index.remove(bytes(""), "audit"));
    EXPECT_TRUE(index.remove(bytes("user"), "users"));
    EXPECT_EQ(index.match(bytes("user.create")), Names{"client0"});
    EXPECT_EQ(index.match(bytes("user.update")), Names{});
    EXPECT_EQ(index.match(bytes("admin.login")), Names{"admins"});
}
