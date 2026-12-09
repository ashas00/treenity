#include <gtest/gtest.h>

import std;
import protocol_constants;
import protocol_types;

TEST(ProtocolConstants, MatchesProtocol) {
    EXPECT_EQ(kMaxFrameSize, 4096u);
    EXPECT_EQ(kLenFieldSize, 4u);
    EXPECT_EQ(kTypeFieldSize, 1u);
    EXPECT_EQ(kFrameHeaderSize, 5u);
    EXPECT_EQ(kClientPidSize, 4u);
    EXPECT_EQ(kStrLenFieldSize, 2u);
    EXPECT_EQ(kMaxRecordSize, 1024u);
    EXPECT_EQ(kMaxNameLength, 32u);
    EXPECT_EQ(kReplyTimeout, std::chrono::seconds{2});
    EXPECT_EQ(kShutdownGrace, std::chrono::seconds{5});
    EXPECT_EQ(kReplySuffix, "@reply.");
    EXPECT_EQ(kConsumerSeparator, ".");
}

TEST(MessageType, FitsInOneByte) {
    EXPECT_EQ(sizeof(MessageType), 1u);
}

TEST(MessageType, MatchesProtocolCodes) {
    EXPECT_EQ(std::to_underlying(MessageType::Create), 0x01);
    EXPECT_EQ(std::to_underlying(MessageType::List), 0x02);
    EXPECT_EQ(std::to_underlying(MessageType::Info), 0x03);
    EXPECT_EQ(std::to_underlying(MessageType::ProduceOpen), 0x04);
    EXPECT_EQ(std::to_underlying(MessageType::Produce), 0x05);
    EXPECT_EQ(std::to_underlying(MessageType::Subscribe), 0x06);
    EXPECT_EQ(std::to_underlying(MessageType::Ready), 0x07);
    EXPECT_EQ(std::to_underlying(MessageType::Commit), 0x08);
    EXPECT_EQ(std::to_underlying(MessageType::Disconnect), 0x09);
    EXPECT_EQ(std::to_underlying(MessageType::Ok), 0x81);
    EXPECT_EQ(std::to_underlying(MessageType::Err), 0x82);
    EXPECT_EQ(std::to_underlying(MessageType::Topics), 0x83);
    EXPECT_EQ(std::to_underlying(MessageType::ClientInfo), 0x84);
    EXPECT_EQ(std::to_underlying(MessageType::Deliver), 0x90);
    EXPECT_EQ(std::to_underlying(MessageType::Shutdown), 0x91);
}

TEST(ErrorType, FitsInOneByte) {
    EXPECT_EQ(sizeof(ErrorType), 1u);
}

TEST(ErrorType, MatchesProtocolCodes) {
    EXPECT_EQ(std::to_underlying(ErrorType::TopicExists), 1);
    EXPECT_EQ(std::to_underlying(ErrorType::TopicNotFound), 2);
    EXPECT_EQ(std::to_underlying(ErrorType::ClientNotFound), 3);
    EXPECT_EQ(std::to_underlying(ErrorType::ClientBusy), 4);
    EXPECT_EQ(std::to_underlying(ErrorType::TooLarge), 5);
    EXPECT_EQ(std::to_underlying(ErrorType::ShuttingDown), 6);
    EXPECT_EQ(std::to_underlying(ErrorType::BadRequest), 7);
}
