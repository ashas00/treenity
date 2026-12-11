#include <gtest/gtest.h>

import std;
import ipc_paths;

namespace {

constexpr std::string_view kIpc = "/tmp/treenity.server.1337";

}  // namespace

TEST(IpcPaths, DefaultServerIpc) {
    EXPECT_EQ(default_server_ipc(1337), kIpc);
}

TEST(IpcPaths, MainPathIsTheIpc) {
    EXPECT_EQ(main_path(kIpc), kIpc);
}

TEST(IpcPaths, ReplyPath) {
    EXPECT_EQ(reply_path(kIpc, 4242), "/tmp/treenity.server.1337@reply.4242");
}

TEST(IpcPaths, ConsumerPath) {
    EXPECT_EQ(consumer_path(kIpc, "client0"), "/tmp/treenity.server.1337.client0");
}

TEST(IpcPaths, ConsumerPathRejectsInvalidName) {
    EXPECT_EQ(consumer_path(kIpc, ""), std::nullopt);
    EXPECT_EQ(consumer_path(kIpc, "../etc"), std::nullopt);
    EXPECT_EQ(consumer_path(kIpc, "a@b"), std::nullopt);
}

TEST(IpcPaths, LockPath) {
    EXPECT_EQ(lock_path(kIpc), "/tmp/treenity.server.1337@lock");
}

// PROTOCOL.md section 5: with '.' instead of '@' these pairs would be the same file.
TEST(IpcPaths, ConsumerNeverCollidesWithReplyFifo) {
    EXPECT_NE(consumer_path(kIpc, "reply.1234"), reply_path(kIpc, 1234));
}

TEST(IpcPaths, ConsumerNeverCollidesWithLockFile) {
    EXPECT_NE(consumer_path(kIpc, "lock"), lock_path(kIpc));
}
