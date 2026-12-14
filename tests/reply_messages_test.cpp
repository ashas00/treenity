#include <gtest/gtest.h>

import std;
import protocol_types;
import reply_messages;

TEST(ReplyMessages, TypesMatchProtocolCodes) {
    EXPECT_EQ(std::to_underlying(OkReply::type), 0x81);
    EXPECT_EQ(std::to_underlying(ErrReply::type), 0x82);
    EXPECT_EQ(std::to_underlying(TopicsReply::type), 0x83);
    EXPECT_EQ(std::to_underlying(ClientInfoReply::type), 0x84);
}

TEST(ReplyMessages, ErrComparesAllFields) {
    const ErrReply a{.code = ErrorType::TopicExists, .message = "topic exists"};

    EXPECT_EQ(a, a);
    EXPECT_NE(a, (ErrReply{.code = ErrorType::TopicNotFound, .message = a.message}));
    EXPECT_NE(a, (ErrReply{.code = a.code, .message = "other"}));
}

TEST(ReplyMessages, TopicsCompareOrderAndContent) {
    const TopicsReply a{.topics = {"a", "b"}};

    EXPECT_EQ(a, (TopicsReply{.topics = {"a", "b"}}));
    EXPECT_NE(a, (TopicsReply{.topics = {"b", "a"}}));
    EXPECT_NE(a, (TopicsReply{.topics = {"a"}}));
}

TEST(ReplyMessages, ClientInfoComparesAllFields) {
    const ClientInfoReply a{
        .subscriber = "s", .topic = "t", .offset = 5, .prefix = "p", .ipc = "/tmp/x"};
    auto changed = [&](auto change) {
        ClientInfoReply b = a;
        change(b);
        return b;
    };

    EXPECT_EQ(a, a);
    EXPECT_NE(a, changed([](ClientInfoReply& b) { b.subscriber = "x"; }));
    EXPECT_NE(a, changed([](ClientInfoReply& b) { b.topic = "x"; }));
    EXPECT_NE(a, changed([](ClientInfoReply& b) { b.offset = 6; }));
    EXPECT_NE(a, changed([](ClientInfoReply& b) { b.prefix = "x"; }));
    EXPECT_NE(a, changed([](ClientInfoReply& b) { b.ipc = "x"; }));
}

TEST(ReplyMessages, VariantHoldsEachReply) {
    const Reply ok = OkReply{};
    const Reply err = ErrReply{.code = ErrorType::BadRequest, .message = ""};

    EXPECT_TRUE(std::holds_alternative<OkReply>(ok));
    EXPECT_TRUE(std::holds_alternative<ErrReply>(err));
    EXPECT_NE(ok, err);
}
