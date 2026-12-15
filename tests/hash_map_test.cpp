#include <gtest/gtest.h>

import std;
import hash_map;

namespace {

// Sends every key to the same bucket, so every insert after the first is a collision.
struct SameBucketHash {
    [[nodiscard]] std::uint64_t operator()(std::string_view) const { return 0; }
};

}  // namespace

TEST(HashMapTest, EmptyMapFindsNothing) {
    HashMap<int> map;
    EXPECT_EQ(map.size(), 0u);
    EXPECT_EQ(map.find("client0"), nullptr);
    EXPECT_EQ(map.find(""), nullptr);
    EXPECT_FALSE(map.erase("client0"));
}

TEST(HashMapTest, InsertedKeyIsFound) {
    HashMap<int> map;
    EXPECT_TRUE(map.insert_or_assign("client0", 4));
    ASSERT_NE(map.find("client0"), nullptr);
    EXPECT_EQ(*map.find("client0"), 4);
    EXPECT_EQ(map.find("client1"), nullptr);
    EXPECT_EQ(map.size(), 1u);
}

TEST(HashMapTest, InsertOfExistingKeyReplacesTheValue) {
    HashMap<std::string> map;
    EXPECT_TRUE(map.insert_or_assign("client0", "orders"));
    EXPECT_FALSE(map.insert_or_assign("client0", "user_events"));
    ASSERT_NE(map.find("client0"), nullptr);
    EXPECT_EQ(*map.find("client0"), "user_events");
    EXPECT_EQ(map.size(), 1u);
}

// The server changes a client's offset in place, through the pointer find() returns.
TEST(HashMapTest, ValueChangesThroughFind) {
    HashMap<int> map;
    map.insert_or_assign("client0", 0);
    *map.find("client0") = 4;
    EXPECT_EQ(*map.find("client0"), 4);

    const HashMap<int>& read_only = map;
    ASSERT_NE(read_only.find("client0"), nullptr);
    EXPECT_EQ(*read_only.find("client0"), 4);
}

TEST(HashMapTest, EraseRemovesOnlyThatKey) {
    HashMap<int> map;
    map.insert_or_assign("client0", 0);
    map.insert_or_assign("client1", 1);

    EXPECT_TRUE(map.erase("client0"));
    EXPECT_EQ(map.find("client0"), nullptr);
    ASSERT_NE(map.find("client1"), nullptr);
    EXPECT_EQ(*map.find("client1"), 1);
    EXPECT_EQ(map.size(), 1u);

    EXPECT_FALSE(map.erase("client0"));
    EXPECT_EQ(map.size(), 1u);
}

TEST(HashMapTest, ErasedKeyCanBeInsertedAgain) {
    HashMap<int> map;
    map.insert_or_assign("client0", 0);
    EXPECT_TRUE(map.erase("client0"));
    EXPECT_TRUE(map.insert_or_assign("client0", 7));
    EXPECT_EQ(*map.find("client0"), 7);
}

TEST(HashMapTest, CollidingKeysAreAllStoredAndFound) {
    HashMap<int, SameBucketHash> map;
    for (int i = 0; i < 20; ++i) {
        EXPECT_TRUE(map.insert_or_assign("client" + std::to_string(i), i));
    }
    EXPECT_EQ(map.size(), 20u);
    for (int i = 0; i < 20; ++i) {
        const int* value = map.find("client" + std::to_string(i));
        ASSERT_NE(value, nullptr) << i;
        EXPECT_EQ(*value, i);
    }
    EXPECT_EQ(map.find("client20"), nullptr);
}

// Erasing from the middle of a chain moves the last entry into the gap: every other key must
// still be found with its own value.
TEST(HashMapTest, EraseFromTheMiddleOfAChainKeepsTheRest) {
    HashMap<int, SameBucketHash> map;
    map.insert_or_assign("a", 1);
    map.insert_or_assign("b", 2);
    map.insert_or_assign("c", 3);

    EXPECT_TRUE(map.erase("b"));
    EXPECT_EQ(map.find("b"), nullptr);
    EXPECT_EQ(*map.find("a"), 1);
    EXPECT_EQ(*map.find("c"), 3);

    EXPECT_TRUE(map.erase("c"));
    EXPECT_TRUE(map.erase("a"));
    EXPECT_EQ(map.size(), 0u);
}

// 1000 keys take the table from 8 buckets through several rehashes, each of which moves every
// entry; the load factor stays at most 3/4.
TEST(HashMapTest, KeysSurviveSeveralRehashes) {
    HashMap<int> map;
    const std::size_t initial_buckets = map.bucket_count();
    for (int i = 0; i < 1000; ++i) {
        map.insert_or_assign("client" + std::to_string(i), i);
    }
    EXPECT_EQ(map.size(), 1000u);
    EXPECT_GE(map.bucket_count(), initial_buckets * 64);
    EXPECT_LE(map.size() * 4, map.bucket_count() * 3);

    for (int i = 0; i < 1000; ++i) {
        const int* value = map.find("client" + std::to_string(i));
        ASSERT_NE(value, nullptr) << i;
        EXPECT_EQ(*value, i);
    }
    for (int i = 0; i < 1000; i += 2) {
        EXPECT_TRUE(map.erase("client" + std::to_string(i)));
    }
    EXPECT_EQ(map.size(), 500u);
    EXPECT_EQ(map.find("client0"), nullptr);
    EXPECT_EQ(*map.find("client999"), 999);
}

// Reference values of 64-bit FNV-1a, so a typo in the constants is caught.
TEST(Fnv1aTest, MatchesReferenceValues) {
    const Fnv1a hash;
    EXPECT_EQ(hash(""), 0xcbf29ce484222325ULL);
    EXPECT_EQ(hash("a"), 0xaf63dc4c8601ec8cULL);
    EXPECT_EQ(hash("foobar"), 0x85944171f73967e8ULL);
}
