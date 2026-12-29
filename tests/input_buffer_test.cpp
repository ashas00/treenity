#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

import std;
import input_buffer;

TEST(InputBufferTest, ReadsAPipeToItsEnd) {
    std::array<int, 2> ends{};
    ASSERT_EQ(::pipe(ends.data()), 0);
    // More than one buffer, so the stream has to refill it.
    const std::string sent(10'000, 'x');
    ASSERT_EQ(::write(ends[1], sent.data(), sent.size()), static_cast<ssize_t>(sent.size()));
    ::close(ends[1]);

    InputBuffer buffer{ends[0]};
    std::istream input{&buffer};
    const std::string received{std::istreambuf_iterator<char>{input}, {}};
    ::close(ends[0]);

    EXPECT_EQ(received, sent);
}

TEST(InputBufferTest, LineArrivesBeforeTheInputEnds) {
    std::array<int, 2> ends{};
    ASSERT_EQ(::pipe(ends.data()), 0);
    ASSERT_EQ(::write(ends[1], "a:1\n", 4), 4);

    InputBuffer buffer{ends[0]};
    std::istream input{&buffer};
    std::string line;
    std::getline(input, line);
    ::close(ends[0]);
    ::close(ends[1]);

    EXPECT_EQ(line, "a:1");
}

TEST(InputBufferTest, FailedReadIsNotTheEndOfTheInput) {
    // A directory opens, but read() refuses it.
    const int directory = ::open("/", O_RDONLY);
    ASSERT_NE(directory, -1);

    InputBuffer buffer{directory};
    std::istream input{&buffer};
    input.get();
    ::close(directory);

    EXPECT_TRUE(input.bad());
}
