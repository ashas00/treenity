#include <fcntl.h>
#include <gtest/gtest.h>
#include <stdlib.h>

import std;
import client_request;
import exit_codes;
import fifo;
import ipc_paths;
import message_codec;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_lock;
import request_messages;

namespace {

using namespace std::chrono_literals;

constexpr std::uint32_t kClientPid = 4242;

// Plays the server's side of PROTOCOL.md section 4 in a temporary directory: the main FIFO, open
// O_RDWR as the server opens it, and the lock file next to it.
class ClientRequestTest : public testing::Test {
protected:
    void SetUp() override {
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_client.XXXXXX").string();
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
        ipc_ = (directory_ / "server").string();
    }

    void TearDown() override { std::filesystem::remove_all(directory_); }

    void start_server() {
        auto node = FifoNode::create(main_path(ipc_));
        ASSERT_TRUE(node);
        main_node_ = std::move(*node);
        auto fifo = Fifo::open(main_path(ipc_), O_RDWR);
        ASSERT_TRUE(fifo);
        main_fifo_ = std::move(*fifo);
        auto lock = LockFile::create(lock_path(ipc_));
        ASSERT_TRUE(lock);
        lock_file_ = std::move(*lock);
    }

    // Reads one request and, if `reply_frame` is given, writes it to the sender's reply FIFO.
    // Returns the request, so the test can check what the client sent.
    std::future<Request> answer_in_background(std::optional<std::vector<std::byte>> reply_frame) {
        return std::async(std::launch::async, [this, reply_frame = std::move(reply_frame)] {
            const auto frame = main_fifo_->read_frame();
            if (!frame || !*frame) {
                throw std::runtime_error{"no request frame"};
            }
            auto request = decode_request(**frame);
            if (!request) {
                throw std::runtime_error{"the request does not decode"};
            }
            if (reply_frame) {
                const auto pid = std::visit([](const auto& message) { return message.client_pid; }, *request);
                auto reply_fifo = Fifo::open(reply_path(ipc_, pid), O_WRONLY | O_NONBLOCK);
                if (!reply_fifo || !reply_fifo->write_frame(*reply_frame)) {
                    throw std::runtime_error{"cannot write the reply"};
                }
            }
            return std::move(*request);
        });
    }

    static std::vector<std::byte> frame_of(const Reply& reply) { return encode(reply).value(); }

    bool reply_fifo_exists() const { return std::filesystem::exists(reply_path(ipc_, kClientPid)); }

    std::filesystem::path directory_;
    std::string ipc_;
    std::optional<FifoNode> main_node_;
    std::optional<Fifo> main_fifo_;
    std::optional<LockFile> lock_file_;
};

}  // namespace

TEST_F(ClientRequestTest, ReplyArrives) {
    start_server();
    const Reply sent = TopicsReply{.topics = {"orders", "user_events"}};
    auto server = answer_in_background(frame_of(sent));

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_TRUE(reply) << reply.error().message;
    EXPECT_EQ(*reply, sent);
    EXPECT_EQ(server.get(), Request{ListRequest{.client_pid = kClientPid}});
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, ErrReplyIsReturnedAsAReply) {
    start_server();
    const Reply sent = ErrReply{.code = ErrorType::TopicExists, .message = "topic 'orders' exists"};
    auto server = answer_in_background(frame_of(sent));

    const Request create = CreateRequest{.client_pid = kClientPid, .topic = "orders"};
    const auto reply = send_with_reply(ipc_, create);

    ASSERT_TRUE(reply) << reply.error().message;
    EXPECT_EQ(*reply, sent);
    EXPECT_EQ(server.get(), create);
}

TEST_F(ClientRequestTest, NoReplyIsAServerFailure) {
    start_server();
    auto server = answer_in_background(std::nullopt);

    const auto started = std::chrono::steady_clock::now();
    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});
    const auto waited = std::chrono::steady_clock::now() - started;

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::ServerFailure);
    EXPECT_GE(waited, kReplyTimeout);
    EXPECT_EQ(server.get(), Request{ListRequest{.client_pid = kClientPid}});
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, UndecodableReplyIsAServerFailure) {
    start_server();
    // A well-formed frame, but a request type where a reply belongs.
    auto server = answer_in_background(encode(ListRequest{.client_pid = 1}).value());

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::ServerFailure);
    EXPECT_EQ(server.get(), Request{ListRequest{.client_pid = kClientPid}});
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, MissingIpcIsInvalidInput) {
    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::InvalidInput);
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, RegularFileIpcIsInvalidInput) {
    std::ofstream{ipc_}.close();

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::InvalidInput);
    EXPECT_EQ(std::filesystem::file_size(ipc_), 0U);
}

TEST_F(ClientRequestTest, FifoWithoutReaderIsInvalidInput) {
    const auto node = FifoNode::create(main_path(ipc_));
    ASSERT_TRUE(node);
    const auto lock = LockFile::create(lock_path(ipc_));
    ASSERT_TRUE(lock);

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::InvalidInput);
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, MissingLockFileIsInvalidInput) {
    start_server();
    lock_file_.reset();

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::InvalidInput);
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, StaleReplyFifoIsReplaced) {
    start_server();
    // As a client killed with SIGKILL leaves it.
    std::ofstream{reply_path(ipc_, kClientPid)}.close();
    auto server = answer_in_background(frame_of(OkReply{}));

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_TRUE(reply) << reply.error().message;
    EXPECT_EQ(server.get(), Request{ListRequest{.client_pid = kClientPid}});
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, LockHeldTooLongIsAServerFailure) {
    start_server();
    const auto held = RequestLock::acquire(lock_path(ipc_), 1s);
    ASSERT_TRUE(held);

    const auto reply = send_with_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().exit_code, ExitCode::ServerFailure);
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, FullMainFifoIsAServerFailure) {
    start_server();
    // Nobody reads, so the requests pile up until one does not fit any more.
    auto filler = Fifo::open(main_path(ipc_), O_WRONLY | O_NONBLOCK);
    ASSERT_TRUE(filler);
    const std::vector<std::byte> byte(1);
    while (filler->write_frame(byte, 1ms)) {
    }

    const auto sent = send_without_reply(ipc_, ListRequest{.client_pid = kClientPid});

    ASSERT_FALSE(sent);
    EXPECT_EQ(sent.error().exit_code, ExitCode::ServerFailure);
}

TEST_F(ClientRequestTest, SendWithoutReplyMakesNoReplyFifo) {
    start_server();
    auto server = answer_in_background(std::nullopt);
    const Request commit = CommitRequest{.client_pid = kClientPid, .subscriber = "worker", .next_offset = 3};

    const auto sent = send_without_reply(ipc_, commit);

    ASSERT_TRUE(sent) << sent.error().message;
    EXPECT_EQ(server.get(), commit);
    EXPECT_FALSE(reply_fifo_exists());
}

TEST_F(ClientRequestTest, SendWithoutReplyToMissingIpcIsInvalidInput) {
    const auto sent = send_without_reply(ipc_, DisconnectRequest{.client_pid = kClientPid, .subscriber = "worker"});

    ASSERT_FALSE(sent);
    EXPECT_EQ(sent.error().exit_code, ExitCode::InvalidInput);
}
