#include <gtest/gtest.h>

import std;
import protocol_constants;

TEST(ProtocolConstants, FrameLayout) {
    EXPECT_EQ(kMaxFrameSize, 4096u);
    EXPECT_EQ(kLenFieldSize, 4u);
    EXPECT_EQ(kTypeFieldSize, 1u);
    EXPECT_EQ(kFrameHeaderSize, 5u);
    EXPECT_EQ(kClientPidSize, 4u);
    EXPECT_EQ(kStrLenFieldSize, 2u);
}

TEST(ProtocolConstants, Limits) {
    EXPECT_EQ(kMaxRecordSize, 1024u);
    EXPECT_EQ(kMaxNameLength, 32u);
}

TEST(ProtocolConstants, Timeouts) {
    EXPECT_EQ(kReplyTimeout, std::chrono::seconds{2});
    EXPECT_EQ(kShutdownGrace, std::chrono::seconds{5});
    EXPECT_EQ(kDeliverTimeout, std::chrono::seconds{1});
}

TEST(ProtocolConstants, ChannelPaths) {
    EXPECT_EQ(kReplySuffix, "@reply.");
    EXPECT_EQ(kConsumerSeparator, ".");
    EXPECT_EQ(kLockSuffix, "@lock");
}
