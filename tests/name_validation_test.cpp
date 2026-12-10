#include <gtest/gtest.h>

import std;
import name_validation;
import protocol_constants;

// The check must be usable at compile time.
static_assert(is_valid_name("orders"));
static_assert(!is_valid_name(""));

TEST(NameValidation, AcceptsSingleCharacter) {
    EXPECT_TRUE(is_valid_name("a"));
}

TEST(NameValidation, AcceptsMaximumLength) {
    EXPECT_TRUE(is_valid_name(std::string(kMaxNameLength, 'a')));
}

TEST(NameValidation, AcceptsEveryAllowedCharacterClass) {
    EXPECT_TRUE(is_valid_name("a.b-c_1"));
    EXPECT_TRUE(is_valid_name("azAZ09"));
}

TEST(NameValidation, RejectsEmpty) {
    EXPECT_FALSE(is_valid_name(""));
}

TEST(NameValidation, RejectsTooLong) {
    EXPECT_FALSE(is_valid_name(std::string(kMaxNameLength + 1, 'a')));
}

TEST(NameValidation, RejectsCharactersOutsideTheRule) {
    EXPECT_FALSE(is_valid_name("reply@1234"));
    EXPECT_FALSE(is_valid_name("a/b"));
    EXPECT_FALSE(is_valid_name("a b"));
}

TEST(NameValidation, RejectsNonAscii) {
    EXPECT_FALSE(is_valid_name("caf\xC3\xA9"));  // "café" in UTF-8
}
