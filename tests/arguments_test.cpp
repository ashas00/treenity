#include <gtest/gtest.h>

import std;
import arguments;

namespace {

// The command line after the program name and the IPC identifier.
std::expected<Command, std::string> parse(std::vector<std::string_view> args) {
    args.insert(args.begin(), "/tmp/server");
    auto parsed = parse_arguments(args);
    if (!parsed) {
        return std::unexpected{parsed.error()};
    }
    EXPECT_EQ(parsed->ipc, "/tmp/server");
    return parsed->command;
}

void expect_command(std::vector<std::string_view> args, const Command& expected) {
    const auto command = parse(std::move(args));
    ASSERT_TRUE(command) << command.error();
    EXPECT_TRUE(*command == expected);
}

// Checks the reason too: a wrong command line must not be refused for another cause by accident.
void expect_error(std::vector<std::string_view> args, std::string_view reason) {
    const auto command = parse(std::move(args));
    ASSERT_FALSE(command);
    EXPECT_TRUE(command.error().contains(reason)) << command.error();
}

}  // namespace

TEST(ArgumentsTest, IpcAndCommandAreNeeded) {
    EXPECT_FALSE(parse_arguments({}));
    const std::vector<std::string_view> only_ipc{"/tmp/server"};
    EXPECT_FALSE(parse_arguments(only_ipc));
}

TEST(ArgumentsTest, UnknownCommand) {
    expect_error({"frobnicate"}, "unknown command");
    expect_error({""}, "unknown command");
}

TEST(ArgumentsTest, Create) {
    expect_command({"create", "user_events"}, CreateCommand{"user_events"});
    expect_error({"create"}, "one argument");
    expect_error({"create", "two", "words"}, "one argument");
    expect_error({"create", "bad/name"}, "invalid topic name");
    expect_error({"create", ""}, "invalid topic name");
}

TEST(ArgumentsTest, List) {
    expect_command({"list"}, ListCommand{});
    expect_error({"list", "extra"}, "no arguments");
}

TEST(ArgumentsTest, Info) {
    expect_command({"info", "client0"}, InfoCommand{"client0"});
    expect_error({"info"}, "one argument");
    expect_error({"info", "client0", "extra"}, "one argument");
    expect_error({"info", "bad name"}, "invalid subscriber name");
}

TEST(ArgumentsTest, Produce) {
    expect_command({"produce", "orders"}, ProduceCommand{.topic = "orders", .raw = false});
    expect_command({"produce", "orders", "--raw"}, ProduceCommand{.topic = "orders", .raw = true});
    expect_error({"produce"}, "produce takes");
    expect_error({"produce", "orders", "--fast"}, "produce takes");
    expect_error({"produce", "orders", "--raw", "--raw"}, "produce takes");
    expect_error({"produce", "bad/name"}, "invalid topic name");
}

TEST(ArgumentsTest, SubscribeWithoutOptions) {
    expect_command({"subscribe", "orders", "client0"},
                   SubscribeCommand{.topic = "orders", .subscriber = "client0"});
    expect_error({"subscribe"}, "subscribe needs");
    expect_error({"subscribe", "orders"}, "subscribe needs");
    expect_error({"subscribe", "bad/name", "client0"}, "invalid topic name");
    expect_error({"subscribe", "orders", "bad/name"}, "invalid subscriber name");
}

TEST(ArgumentsTest, SubscribeOptionsInAnyOrder) {
    const SubscribeCommand expected{
        .topic = "orders", .subscriber = "client0", .prefix = "user.", .offset = 7, .raw = true};
    expect_command({"subscribe", "orders", "client0", "--prefix", "user.", "--offset", "7", "--raw"},
                   expected);
    expect_command({"subscribe", "orders", "client0", "--raw", "--offset", "7", "--prefix", "user."},
                   expected);
}

TEST(ArgumentsTest, NamesAndValuesMayLookLikeOptions) {
    expect_command({"subscribe", "--raw", "--offset", "--prefix", "--raw"},
                   SubscribeCommand{.topic = "--raw", .subscriber = "--offset", .prefix = "--raw"});
}

TEST(ArgumentsTest, SubscribeBadOptions) {
    expect_error({"subscribe", "orders", "client0", "extra"}, "unknown argument");
    expect_error({"subscribe", "orders", "client0", "--prefix"}, "needs a value");
    expect_error({"subscribe", "orders", "client0", "--offset"}, "needs a value");
    expect_error({"subscribe", "orders", "client0", "--raw", "--raw"}, "given twice");
    expect_error({"subscribe", "orders", "client0", "--offset", "1", "--offset", "2"}, "given twice");
}

TEST(ArgumentsTest, OffsetFitsInU32) {
    expect_command({"subscribe", "orders", "client0", "--offset", "0"},
                   SubscribeCommand{.topic = "orders", .subscriber = "client0", .offset = 0});
    expect_command({"subscribe", "orders", "client0", "--offset", "4294967295"},
                   SubscribeCommand{.topic = "orders", .subscriber = "client0", .offset = 4294967295});
    for (const std::string_view offset : {"4294967296", "-1", "+5", "12abc", " 1", "1.5", "minus-one", ""}) {
        SCOPED_TRACE(offset);
        expect_error({"subscribe", "orders", "client0", "--offset", offset}, "invalid offset");
    }
}
