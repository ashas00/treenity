#include <gtest/gtest.h>

import std;
import exit_codes;
import protocol_types;

// The mapping must be usable at compile time.
static_assert(exit_code_for(ErrorType::TopicExists) == ExitCode::NotFoundOrBusy);

TEST(ExitCode, MatchesProtocolValues) {
    EXPECT_EQ(std::to_underlying(ExitCode::Success), 0);
    EXPECT_EQ(std::to_underlying(ExitCode::InvalidInput), 1);
    EXPECT_EQ(std::to_underlying(ExitCode::NotFoundOrBusy), 2);
    EXPECT_EQ(std::to_underlying(ExitCode::ServerFailure), 3);
}

TEST(ExitCodeFor, TopicExistsIsTwo) {
    EXPECT_EQ(exit_code_for(ErrorType::TopicExists), ExitCode::NotFoundOrBusy);
}

TEST(ExitCodeFor, TopicNotFoundIsTwo) {
    EXPECT_EQ(exit_code_for(ErrorType::TopicNotFound), ExitCode::NotFoundOrBusy);
}

TEST(ExitCodeFor, ClientNotFoundIsTwo) {
    EXPECT_EQ(exit_code_for(ErrorType::ClientNotFound), ExitCode::NotFoundOrBusy);
}

TEST(ExitCodeFor, ClientBusyIsTwo) {
    EXPECT_EQ(exit_code_for(ErrorType::ClientBusy), ExitCode::NotFoundOrBusy);
}

TEST(ExitCodeFor, TooLargeIsOne) {
    EXPECT_EQ(exit_code_for(ErrorType::TooLarge), ExitCode::InvalidInput);
}

TEST(ExitCodeFor, ShuttingDownIsThree) {
    EXPECT_EQ(exit_code_for(ErrorType::ShuttingDown), ExitCode::ServerFailure);
}

TEST(ExitCodeFor, BadRequestIsThree) {
    EXPECT_EQ(exit_code_for(ErrorType::BadRequest), ExitCode::ServerFailure);
}

TEST(ExitCodeFor, UnknownCodeIsThree) {
    EXPECT_EQ(exit_code_for(static_cast<ErrorType>(0xFF)), ExitCode::ServerFailure);
}
