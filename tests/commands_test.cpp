#include <gtest/gtest.h>

import std;
import commands;
import exit_codes;
import protocol_types;
import reply_messages;

TEST(CommandsTest, CreateConfirmsTheTopic) {
    const auto output = create_output(OkReply{});
    ASSERT_TRUE(output);
    EXPECT_EQ(*output, "topic created");
}

TEST(CommandsTest, ListJoinsTheNamesInTheirOrder) {
    const auto output = list_output(TopicsReply{{"user_events", "orders", "a"}});
    ASSERT_TRUE(output);
    EXPECT_EQ(*output, "user_events,orders,a");
}

TEST(CommandsTest, ListWithoutTopicsIsAnEmptyLine) {
    const auto output = list_output(TopicsReply{});
    ASSERT_TRUE(output);
    EXPECT_EQ(*output, "");
}

TEST(CommandsTest, ErrReplyGivesItsExitCodeAndMessage) {
    const auto exists = create_output(ErrReply{ErrorType::TopicExists, "topic 'orders' already exists"});
    ASSERT_FALSE(exists);
    EXPECT_EQ(exists.error().exit_code, ExitCode::NotFoundOrBusy);
    EXPECT_EQ(exists.error().message, "topic 'orders' already exists");

    const auto stopping = list_output(ErrReply{ErrorType::ShuttingDown, "shutting down"});
    ASSERT_FALSE(stopping);
    EXPECT_EQ(stopping.error().exit_code, ExitCode::ServerFailure);
}

TEST(CommandsTest, ReplyOfAnotherTypeIsAServerFailure) {
    const auto created = create_output(TopicsReply{});
    ASSERT_FALSE(created);
    EXPECT_EQ(created.error().exit_code, ExitCode::ServerFailure);

    const auto listed = list_output(OkReply{});
    ASSERT_FALSE(listed);
    EXPECT_EQ(listed.error().exit_code, ExitCode::ServerFailure);
}
