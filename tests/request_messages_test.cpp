#include <gtest/gtest.h>

import std;
import protocol_types;
import request_messages;

TEST(RequestMessages, TypesMatchProtocolCodes) {
    EXPECT_EQ(std::to_underlying(CreateRequest::type), 0x01);
    EXPECT_EQ(std::to_underlying(ListRequest::type), 0x02);
    EXPECT_EQ(std::to_underlying(InfoRequest::type), 0x03);
    EXPECT_EQ(std::to_underlying(ProduceOpenRequest::type), 0x04);
    EXPECT_EQ(std::to_underlying(ProduceRequest::type), 0x05);
    EXPECT_EQ(std::to_underlying(SubscribeRequest::type), 0x06);
    EXPECT_EQ(std::to_underlying(ReadyRequest::type), 0x07);
    EXPECT_EQ(std::to_underlying(CommitRequest::type), 0x08);
    EXPECT_EQ(std::to_underlying(DisconnectRequest::type), 0x09);
}

TEST(RequestMessages, OnlyCommitAndDisconnectGetNoReply) {
    EXPECT_TRUE(expects_reply(CreateRequest{}));
    EXPECT_TRUE(expects_reply(ListRequest{}));
    EXPECT_TRUE(expects_reply(InfoRequest{}));
    EXPECT_TRUE(expects_reply(ProduceOpenRequest{}));
    EXPECT_TRUE(expects_reply(ProduceRequest{}));
    EXPECT_TRUE(expects_reply(SubscribeRequest{}));
    EXPECT_TRUE(expects_reply(ReadyRequest{}));
    EXPECT_FALSE(expects_reply(CommitRequest{}));
    EXPECT_FALSE(expects_reply(DisconnectRequest{}));
}

TEST(RequestMessages, ClientPidTakesPartInEquality) {
    EXPECT_EQ((ListRequest{.client_pid = 7}), (ListRequest{.client_pid = 7}));
    EXPECT_NE((ListRequest{.client_pid = 7}), (ListRequest{.client_pid = 8}));
}

TEST(RequestMessages, ProduceComparesAllFields) {
    const ProduceRequest a{
        .client_pid = 1, .topic = "t", .key = {std::byte{'k'}}, .value = {std::byte{'v'}}};
    auto changed = [&](auto change) {
        ProduceRequest b = a;
        change(b);
        return b;
    };

    EXPECT_EQ(a, a);
    EXPECT_NE(a, changed([](ProduceRequest& b) { b.topic = "x"; }));
    EXPECT_NE(a, changed([](ProduceRequest& b) { b.key.clear(); }));
    EXPECT_NE(a, changed([](ProduceRequest& b) { b.value.clear(); }));
}

// "--offset 0" and "no --offset" are different requests and must not compare equal.
TEST(RequestMessages, SubscribeOffsetZeroIsNotNoOffset) {
    const SubscribeRequest without{
        .client_pid = 1, .topic = "t", .subscriber = "s", .prefix = "", .offset = std::nullopt};
    SubscribeRequest with_zero = without;
    with_zero.offset = 0;

    EXPECT_FALSE(without.offset.has_value());
    EXPECT_NE(without, with_zero);
}

TEST(RequestMessages, VariantHoldsEachRequest) {
    const Request create = CreateRequest{.client_pid = 1, .topic = "t"};
    const Request commit = CommitRequest{.client_pid = 1, .subscriber = "s", .next_offset = 4};

    EXPECT_TRUE(std::holds_alternative<CreateRequest>(create));
    EXPECT_TRUE(std::holds_alternative<CommitRequest>(commit));
    EXPECT_NE(create, commit);
}
