#include <gtest/gtest.h>
#include <stdlib.h>

import std;
import request_lock;

namespace {

using namespace std::chrono_literals;

// Every test gets its own directory, so tests running in parallel never share a lock file.
class RequestLockTest : public testing::Test {
protected:
    void SetUp() override {
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_lock.XXXXXX").string();
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
        path_ = (directory_ / "server@lock").string();
    }

    void TearDown() override { std::filesystem::remove_all(directory_); }

    std::filesystem::path directory_;
    std::string path_;
};

}  // namespace

TEST_F(RequestLockTest, LockFileIsRemovedWithItsOwner) {
    {
        const auto file = LockFile::create(path_);
        ASSERT_TRUE(file);
        EXPECT_TRUE(std::filesystem::is_regular_file(file->path()));
    }
    EXPECT_FALSE(std::filesystem::exists(path_));
}

TEST_F(RequestLockTest, CreateFailsIfLockFileExists) {
    const auto first = LockFile::create(path_);
    ASSERT_TRUE(first);
    const auto second = LockFile::create(path_);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.error(), std::errc::file_exists);
}

TEST_F(RequestLockTest, AcquireFailsWithoutLockFile) {
    const auto lock = RequestLock::acquire(path_, 1s);
    ASSERT_FALSE(lock);
    EXPECT_EQ(lock.error(), std::errc::no_such_file_or_directory);
}

TEST_F(RequestLockTest, SecondClientWaitsForRelease) {
    const auto file = LockFile::create(path_);
    ASSERT_TRUE(file);
    auto first = RequestLock::acquire(path_, 1s);
    ASSERT_TRUE(first);

    // A flock belongs to the open file description, so a second open() in the same process
    // conflicts with the first, as a second client process would.
    std::atomic<bool> second_acquired{false};
    std::jthread second_client{[&] {
        const auto second = RequestLock::acquire(path_, 1s);
        second_acquired = second.has_value();
    }};

    std::this_thread::sleep_for(100ms);
    EXPECT_FALSE(second_acquired);

    { const RequestLock released = std::move(*first); }
    second_client.join();
    EXPECT_TRUE(second_acquired);
}

TEST_F(RequestLockTest, AcquireGivesUpAfterTheTimeout) {
    const auto file = LockFile::create(path_);
    ASSERT_TRUE(file);
    const auto held = RequestLock::acquire(path_, 1s);
    ASSERT_TRUE(held);

    const auto start = std::chrono::steady_clock::now();
    const auto second = RequestLock::acquire(path_, 100ms);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ASSERT_FALSE(second);
    EXPECT_EQ(second.error(), std::errc::timed_out);
    EXPECT_GE(elapsed, 100ms);
    EXPECT_LT(elapsed, 1s);
}

TEST_F(RequestLockTest, TryAcquireDoesNotWaitForAHeldLock) {
    const auto file = LockFile::create(path_);
    ASSERT_TRUE(file);
    auto held = RequestLock::acquire(path_, 1s);
    ASSERT_TRUE(held);

    const auto busy = RequestLock::try_acquire(path_);
    ASSERT_TRUE(busy);
    EXPECT_FALSE(busy->has_value());

    { const RequestLock released = std::move(*held); }
    const auto free = RequestLock::try_acquire(path_);
    ASSERT_TRUE(free);
    EXPECT_TRUE(free->has_value());
}

TEST_F(RequestLockTest, TryAcquireFailsWithoutLockFile) {
    const auto lock = RequestLock::try_acquire(path_);
    ASSERT_FALSE(lock);
    EXPECT_EQ(lock.error(), std::errc::no_such_file_or_directory);
}
