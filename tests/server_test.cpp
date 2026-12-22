#include <fcntl.h>
#include <gtest/gtest.h>
#include <stdlib.h>

import std;
import fifo;
import frame_codec;
import ipc_paths;
import message_codec;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_lock;
import request_messages;
import server;

namespace {

using namespace std::chrono_literals;

// A client as PROTOCOL.md section 4 describes it: its reply FIFO is open before it sends.
struct TestClient {
    std::uint32_t pid;
    FifoNode reply_node;
    Fifo reply;
};

// Every test runs a server in its own directory, so tests running in parallel never share a FIFO.
class ServerTest : public testing::Test {
protected:
    void SetUp() override {
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_server.XXXXXX").string();
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
        ipc_ = (directory_ / "server").string();
    }

    void TearDown() override { std::filesystem::remove_all(directory_); }

    Server start_server() {
        auto server = Server::start(ipc_);
        if (!server) {
            throw std::runtime_error{"cannot start the server: " + server.error().message()};
        }
        return std::move(*server);
    }

    TestClient connect(std::uint32_t pid) {
        auto node = FifoNode::create(reply_path(ipc_, pid));
        if (!node) {
            throw std::runtime_error{"cannot create the reply FIFO"};
        }
        auto reply = Fifo::open(node->path(), O_RDONLY | O_NONBLOCK);
        if (!reply) {
            throw std::runtime_error{"cannot open the reply FIFO"};
        }
        return TestClient{pid, std::move(*node), std::move(*reply)};
    }

    // Writes one frame to the main FIFO. The server holds it open, so opening does not block.
    void send_frame(std::span<const std::byte> frame) {
        auto main_fifo = Fifo::open(main_path(ipc_), O_WRONLY);
        ASSERT_TRUE(main_fifo.has_value());
        ASSERT_TRUE(main_fifo->write_frame(frame).has_value());
    }

    void send(const Request& request) {
        const auto frame = encode(request);
        ASSERT_TRUE(frame.has_value());
        send_frame(*frame);
    }

    static Reply receive(TestClient& client) {
        const auto frame = client.reply.read_frame();
        if (!frame || !*frame) {
            throw std::runtime_error{"no reply frame"};
        }
        const auto reply = decode_reply(**frame);
        if (!reply) {
            throw std::runtime_error{"a reply that does not decode"};
        }
        return *reply;
    }

    std::filesystem::path directory_;
    std::string ipc_;
};

std::optional<ErrorType> error_code(const Reply& reply) {
    if (const auto* error = std::get_if<ErrReply>(&reply)) {
        return error->code;
    }
    return std::nullopt;
}

}  // namespace

TEST_F(ServerTest, StartCreatesTheFilesAndTheServerRemovesThem) {
    {
        const Server server = start_server();
        EXPECT_EQ(server.ipc(), ipc_);
        EXPECT_TRUE(std::filesystem::is_fifo(main_path(ipc_)));
        EXPECT_TRUE(std::filesystem::is_regular_file(lock_path(ipc_)));
    }
    EXPECT_FALSE(std::filesystem::exists(main_path(ipc_)));
    EXPECT_FALSE(std::filesystem::exists(lock_path(ipc_)));
}

// A server that crashed with the same PID left its files behind.
TEST_F(ServerTest, StartReplacesLeftoverFiles) {
    std::ofstream{main_path(ipc_)} << "left over";
    std::ofstream{lock_path(ipc_)} << "left over";
    const Server server = start_server();
    EXPECT_TRUE(std::filesystem::is_fifo(main_path(ipc_)));
}

TEST_F(ServerTest, CreateThenListOverTheFifos) {
    Server server = start_server();
    TestClient client = connect(4242);

    send(CreateRequest{.client_pid = client.pid, .topic = "user_events"});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{OkReply{}});

    send(CreateRequest{.client_pid = client.pid, .topic = "user_events"});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(error_code(receive(client)), ErrorType::TopicExists);

    send(ListRequest{.client_pid = client.pid});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), (Reply{TopicsReply{{"user_events"}}}));
}

TEST_F(ServerTest, ProduceOverTheFifos) {
    Server server = start_server();
    TestClient client = connect(4242);

    send(ProduceOpenRequest{.client_pid = client.pid, .topic = "orders"});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(error_code(receive(client)), ErrorType::TopicNotFound);

    send(CreateRequest{.client_pid = client.pid, .topic = "orders"});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{OkReply{}});

    send(ProduceOpenRequest{.client_pid = client.pid, .topic = "orders"});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{OkReply{}});

    // The largest message there is, then one byte more: it still fits in a frame, so the server
    // must answer it with TOO_LARGE.
    std::vector<std::byte> value(kMaxRecordSize);
    send(ProduceRequest{.client_pid = client.pid, .topic = "orders", .key = {}, .value = value});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{OkReply{}});

    value.push_back(std::byte{0});
    send(ProduceRequest{.client_pid = client.pid, .topic = "orders", .key = {}, .value = value});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(error_code(receive(client)), ErrorType::TooLarge);
}

// The reply goes to the FIFO of the PID in the request, not to whoever asked last.
TEST_F(ServerTest, EachClientGetsItsOwnReply) {
    Server server = start_server();
    TestClient first = connect(1001);
    TestClient second = connect(1002);

    send(CreateRequest{.client_pid = second.pid, .topic = "orders"});
    ASSERT_TRUE(server.serve_one().has_value());
    send(ListRequest{.client_pid = first.pid});
    ASSERT_TRUE(server.serve_one().has_value());

    EXPECT_EQ(receive(second), Reply{OkReply{}});
    EXPECT_EQ(receive(first), (Reply{TopicsReply{{"orders"}}}));
}

// A CREATE whose topic length says more bytes than the frame holds: the header and the PID are
// fine, the fields are not.
TEST_F(ServerTest, RequestThatDoesNotDecodeGetsBadRequest) {
    Server server = start_server();
    TestClient client = connect(4242);

    const std::vector<std::byte> payload{std::byte{0x92}, std::byte{0x10}, std::byte{0}, std::byte{0},
                                         std::byte{0xff}, std::byte{0xff}};
    const auto frame = encode_frame(MessageType::Create, payload);
    ASSERT_TRUE(frame.has_value());
    send_frame(*frame);
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(error_code(receive(client)), ErrorType::BadRequest);
}

// A client that died before its reply: the server drops the reply and serves the next one.
TEST_F(ServerTest, ClientWithoutReplyFifoIsSkipped) {
    Server server = start_server();
    TestClient client = connect(4242);

    send(ListRequest{.client_pid = 9999});
    ASSERT_TRUE(server.serve_one().has_value());

    send(ListRequest{.client_pid = client.pid});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{TopicsReply{}});
}

TEST_F(ServerTest, CommitAndDisconnectGetNoReply) {
    Server server = start_server();
    TestClient client = connect(4242);

    send(CommitRequest{.client_pid = client.pid, .subscriber = "client0", .next_offset = 1});
    ASSERT_TRUE(server.serve_one().has_value());
    send(DisconnectRequest{.client_pid = client.pid, .subscriber = "client0"});
    ASSERT_TRUE(server.serve_one().has_value());

    const auto readable = client.reply.wait_readable(100ms);
    ASSERT_TRUE(readable.has_value());
    EXPECT_FALSE(*readable);
}

// Two bytes of a length field and then nothing: after 100 ms the server drops them (ADR 0004)
// and the next frame is read from its start.
TEST_F(ServerTest, BrokenFrameIsDroppedAndTheNextOneServed) {
    Server server = start_server();
    TestClient client = connect(4242);

    {
        auto main_fifo = Fifo::open(main_path(ipc_), O_WRONLY);
        ASSERT_TRUE(main_fifo.has_value());
        const std::array<std::byte, 2> half_length{std::byte{9}, std::byte{0}};
        ASSERT_TRUE(main_fifo->write_frame(half_length).has_value());
    }
    ASSERT_TRUE(server.serve_one().has_value());

    send(ListRequest{.client_pid = client.pid});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{TopicsReply{}});
}

// The loop waits in steps, so it can check for a stop signal in between (#48).
TEST_F(ServerTest, WaitForRequestTimesOutOrSeesTheNextFrame) {
    Server server = start_server();

    const auto idle = server.wait_for_request(50ms);
    ASSERT_TRUE(idle.has_value());
    EXPECT_FALSE(*idle);

    send(ListRequest{.client_pid = 4242});
    const auto waiting = server.wait_for_request(50ms);
    ASSERT_TRUE(waiting.has_value());
    EXPECT_TRUE(*waiting);
}

// Issue #69: len out of range, then the rest of that frame. Without the drain its bytes would be
// read as the next frame; after it, a whole frame written later is read and answered.
TEST_F(ServerTest, FrameAfterABadLenIsServedOnceDrained) {
    Server server = start_server();
    TestClient client = connect(4242);

    const std::vector<std::byte> bad_len_and_rest(64, std::byte{0xff});
    send_frame(bad_len_and_rest);
    ASSERT_TRUE(server.serve_one().has_value());

    send(ListRequest{.client_pid = client.pid});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{TopicsReply{}});
}

// While a client holds the request lock, it may be halfway through a frame, so the server keeps
// draining until it can take the lock itself (ADR 0004). What the client writes before it
// releases the lock is dropped; the next frame is served.
TEST_F(ServerTest, DrainWaitsForTheClientHoldingTheLock) {
    Server server = start_server();
    TestClient client = connect(4242);

    auto held = RequestLock::acquire(lock_path(ipc_), 1s);
    ASSERT_TRUE(held.has_value());
    const std::vector<std::byte> bad_len(4, std::byte{0xff});
    send_frame(bad_len);

    std::expected<void, std::error_code> served;
    std::jthread server_thread{[&] { served = server.serve_one(); }};
    std::this_thread::sleep_for(100ms);
    const std::vector<std::byte> late_junk(16, std::byte{0x01});
    send_frame(late_junk);
    { const RequestLock released = std::move(*held); }
    server_thread.join();
    ASSERT_TRUE(served.has_value());

    send(ListRequest{.client_pid = client.pid});
    ASSERT_TRUE(server.serve_one().has_value());
    EXPECT_EQ(receive(client), Reply{TopicsReply{}});
}
