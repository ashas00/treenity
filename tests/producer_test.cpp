#include <fcntl.h>
#include <gtest/gtest.h>
#include <stdlib.h>

import std;
import arguments;
import client_request;
import exit_codes;
import fifo;
import ipc_paths;
import message_codec;
import producer;
import protocol_types;
import reply_messages;
import request_lock;
import request_messages;

namespace {

constexpr std::uint32_t kClientPid = 4242;

std::vector<std::byte> bytes(std::string_view text) {
    const auto view = std::as_bytes(std::span{text});
    return {view.begin(), view.end()};
}

// Plays the server in a temporary directory: gives each request the next of the replies it was
// started with, then removes its files as a server that stops.
class ProducerTest : public testing::Test {
protected:
    void SetUp() override {
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_producer.XXXXXX").string();
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
        ipc_ = (directory_ / "server").string();
    }

    void TearDown() override { std::filesystem::remove_all(directory_); }

    // The future holds the requests in the order they came.
    std::future<std::vector<Request>> serve(std::vector<Reply> replies) {
        auto node = FifoNode::create(main_path(ipc_)).value();
        auto fifo = Fifo::open(main_path(ipc_), O_RDWR).value();
        auto lock = LockFile::create(lock_path(ipc_)).value();
        return std::async(std::launch::async, [this, replies = std::move(replies), node = std::move(node),
                                               fifo = std::move(fifo), lock = std::move(lock)] mutable {
            std::vector<Request> requests;
            for (std::size_t i = 0; i < replies.size(); ++i) {
                const auto frame = fifo.read_frame().value().value();
                requests.push_back(decode_request(frame).value());
                if (i + 1 == replies.size()) {
                    // Gone before the last reply, so the client's next request finds no server.
                    const auto removed_node = std::move(node);
                    const auto removed_lock = std::move(lock);
                }
                auto reply_fifo = Fifo::open(reply_path(ipc_, kClientPid), O_WRONLY | O_NONBLOCK).value();
                reply_fifo.write_frame(encode(replies[i]).value()).value();
            }
            return requests;
        });
    }

    std::expected<void, ClientFailure> produce(const std::string& text) {
        std::istringstream input{text};
        return run_produce(ipc_, kClientPid, ProduceCommand{.topic = "orders"}, input);
    }

    std::filesystem::path directory_;
    std::string ipc_;
};

}  // namespace

TEST_F(ProducerTest, RecordsAreSentInOrderAfterTheTopicCheck) {
    auto server = serve({OkReply{}, OkReply{}, OkReply{}});

    const auto produced = produce("a:1\nb:2\n");

    ASSERT_TRUE(produced) << produced.error().message;
    EXPECT_EQ(server.get(), (std::vector<Request>{
                                ProduceOpenRequest{kClientPid, "orders"},
                                ProduceRequest{kClientPid, "orders", bytes("a"), bytes("1")},
                                ProduceRequest{kClientPid, "orders", bytes("b"), bytes("2")},
                            }));
}

TEST_F(ProducerTest, MissingTopicStopsBeforeTheInputIsRead) {
    auto server = serve({ErrReply{ErrorType::TopicNotFound, "no such topic"}});
    std::istringstream input{"a:1\n"};

    const auto produced = run_produce(ipc_, kClientPid, ProduceCommand{.topic = "orders"}, input);

    ASSERT_FALSE(produced);
    EXPECT_EQ(produced.error().exit_code, ExitCode::NotFoundOrBusy);
    EXPECT_EQ(input.tellg(), 0);
    EXPECT_EQ(server.get().size(), 1U);
}

TEST_F(ProducerTest, BrokenRecordStopsAfterTheOnesBeforeIt) {
    auto server = serve({OkReply{}, OkReply{}});

    const auto produced = produce("a:1\nno colon\nb:2\n");

    ASSERT_FALSE(produced);
    EXPECT_EQ(produced.error().exit_code, ExitCode::InvalidInput);
    EXPECT_TRUE(produced.error().message.starts_with("line 2:")) << produced.error().message;
    EXPECT_EQ(server.get().size(), 2U);
}

TEST_F(ProducerTest, TooLargeReplyIsInvalidInput) {
    auto server = serve({OkReply{}, ErrReply{ErrorType::TooLarge, "too large"}});

    const auto produced = produce("a:1\nb:2\n");

    ASSERT_FALSE(produced);
    EXPECT_EQ(produced.error().exit_code, ExitCode::InvalidInput);
    EXPECT_EQ(server.get().size(), 2U);
}

// The same missing FIFO is exit 1 for the first request: there the server was never reached.
TEST_F(ProducerTest, ServerGoneBetweenRecordsIsAServerFailure) {
    auto server = serve({OkReply{}, OkReply{}});

    const auto produced = produce("a:1\nb:2\n");

    ASSERT_FALSE(produced);
    EXPECT_EQ(produced.error().exit_code, ExitCode::ServerFailure);
    EXPECT_EQ(server.get().size(), 2U);
}

TEST_F(ProducerTest, MissingServerIsInvalidInput) {
    const auto produced = produce("a:1\n");

    ASSERT_FALSE(produced);
    EXPECT_EQ(produced.error().exit_code, ExitCode::InvalidInput);
}
