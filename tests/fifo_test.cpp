#include <fcntl.h>
#include <gtest/gtest.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

import std;
import fifo;
import frame_codec;
import protocol_constants;
import protocol_types;

namespace {

using namespace std::chrono_literals;

std::vector<std::byte> bytes_of(std::initializer_list<std::uint8_t> values) {
    std::vector<std::byte> result;
    for (std::uint8_t value : values) {
        result.push_back(std::byte{value});
    }
    return result;
}

// Every test gets its own directory, so tests running in parallel never share a FIFO.
class FifoTest : public testing::Test {
protected:
    void SetUp() override {
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_fifo.XXXXXX").string();
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
        path_ = (directory_ / "channel").string();
    }

    void TearDown() override { std::filesystem::remove_all(directory_); }

    // A reader opened first, as the client opens its reply FIFO, then a writer.
    std::pair<Fifo, Fifo> open_pair() {
        auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
        auto writer = Fifo::open(path_, O_WRONLY);
        if (!reader || !writer) {
            throw std::runtime_error{"cannot open the test FIFO"};
        }
        return {std::move(*reader), std::move(*writer)};
    }

    // Fills the FIFO until a write would block, through an end of its own, and returns that end:
    // the bytes stay in the FIFO while it is open. Closed by the test.
    int fill_until_full() {
        const int filler = ::open(path_.c_str(), O_WRONLY | O_NONBLOCK);
        if (filler == -1) {
            throw std::runtime_error{"cannot open the test FIFO"};
        }
        // Big writes first, then single bytes for the space a big one no longer fits in.
        for (const std::size_t chunk : {kMaxFrameSize, std::size_t{1}}) {
            const std::vector<char> bytes(chunk, 'x');
            while (::write(filler, bytes.data(), bytes.size()) > 0) {
            }
        }
        return filler;
    }

    // Reads that many bytes out of the FIFO.
    void make_room(std::size_t size) {
        const int drain = ::open(path_.c_str(), O_RDONLY | O_NONBLOCK);
        std::vector<char> bytes(size);
        const ssize_t got = ::read(drain, bytes.data(), bytes.size());
        ::close(drain);
        ASSERT_EQ(got, static_cast<ssize_t>(size));
    }

    // Less than the frame the tests then write.
    static constexpr std::size_t kAFewBytes = 50;

    std::filesystem::path directory_;
    std::string path_;
};

}  // namespace

TEST_F(FifoTest, NodeIsRemovedWithItsOwner) {
    {
        const auto node = FifoNode::create(path_);
        ASSERT_TRUE(node);
        EXPECT_TRUE(std::filesystem::is_fifo(node->path()));
    }
    EXPECT_FALSE(std::filesystem::exists(path_));
}

TEST_F(FifoTest, CreateFailsIfPathExists) {
    const auto first = FifoNode::create(path_);
    ASSERT_TRUE(first);
    const auto second = FifoNode::create(path_);
    ASSERT_FALSE(second);
    EXPECT_EQ(second.error(), std::errc::file_exists);
}

TEST_F(FifoTest, LargestFrameArrivesWhole) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto [reader, writer] = open_pair();
    // Larger than PIPE_BUF on macOS (512), so the write is not atomic there.
    const auto frame = encode_frame(MessageType::Produce, std::vector<std::byte>(kMaxPayloadSize));
    ASSERT_TRUE(frame);

    ASSERT_TRUE(writer.write_frame(*frame));
    const auto readable = reader.wait_readable(kReplyTimeout);
    ASSERT_TRUE(readable);
    EXPECT_TRUE(*readable);

    const auto received = reader.read_frame();
    ASSERT_TRUE(received);
    ASSERT_TRUE(*received);
    EXPECT_EQ(**received, *frame);
}

TEST_F(FifoTest, FrameWrittenInPiecesIsReadWhole) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    const int writer = ::open(path_.c_str(), O_WRONLY);
    ASSERT_NE(writer, -1);
    const auto frame = bytes_of({0x04, 0x00, 0x00, 0x00, 0x01, 0xAA, 0xBB, 0xCC});

    // The reader gets half of the len field, waits, then gets the rest.
    ASSERT_EQ(::write(writer, frame.data(), 2), 2);
    std::jthread late_writer{[&] {
        std::this_thread::sleep_for(50ms);
        (void)::write(writer, frame.data() + 2, frame.size() - 2);
    }};

    const auto received = reader->read_frame();
    late_writer.join();
    ::close(writer);
    ASSERT_TRUE(received);
    ASSERT_TRUE(*received);
    EXPECT_EQ(**received, frame);
}

TEST_F(FifoTest, EndOfStreamAfterWriterCloses) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto [reader, writer] = open_pair();
    const auto frame = encode_frame(MessageType::Shutdown, {});
    ASSERT_TRUE(frame);
    ASSERT_TRUE(writer.write_frame(*frame));
    { const Fifo closed = std::move(writer); }

    const auto first = reader.read_frame();
    ASSERT_TRUE(first);
    EXPECT_TRUE(*first);
    const auto second = reader.read_frame();
    ASSERT_TRUE(second);
    EXPECT_FALSE(*second);
}

TEST_F(FifoTest, StreamEndingInsideFrameIsAnError) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    const int writer = ::open(path_.c_str(), O_WRONLY);
    ASSERT_NE(writer, -1);
    // len promises 4 more bytes, only 2 come.
    const auto truncated = bytes_of({0x04, 0x00, 0x00, 0x00, 0x01, 0xAA});
    ASSERT_EQ(::write(writer, truncated.data(), truncated.size()),
              static_cast<ssize_t>(truncated.size()));
    ::close(writer);

    const auto received = reader->read_frame();
    ASSERT_FALSE(received);
    EXPECT_EQ(received.error(), std::errc::bad_message);
}

TEST_F(FifoTest, LenOutOfRangeIsAnError) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto [reader, writer] = open_pair();
    // write_frame() only checks the size, so it can send a frame whose len is 0.
    ASSERT_TRUE(writer.write_frame(bytes_of({0x00, 0x00, 0x00, 0x00})));

    const auto received = reader.read_frame();
    ASSERT_FALSE(received);
    EXPECT_EQ(received.error(), std::errc::bad_message);
}

TEST_F(FifoTest, WaitReadableTimesOut) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto [reader, writer] = open_pair();

    const auto start = std::chrono::steady_clock::now();
    const auto readable = reader.wait_readable(100ms);
    ASSERT_TRUE(readable);
    EXPECT_FALSE(*readable);
    EXPECT_GE(std::chrono::steady_clock::now() - start, 100ms);
}

TEST_F(FifoTest, WriteRejectsOversizedFrame) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto [reader, writer] = open_pair();

    const auto written = writer.write_frame(std::vector<std::byte>(kMaxFrameSize + 1));
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(), std::errc::message_size);
}

TEST_F(FifoTest, WriteWithoutReaderReportsBrokenPipe) {
    // The server ignores SIGPIPE, so a dead consumer shows up as EPIPE instead of killing it.
    ::signal(SIGPIPE, SIG_IGN);
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto [reader, writer] = open_pair();
    { const Fifo closed = std::move(reader); }

    const auto frame = encode_frame(MessageType::Shutdown, {});
    ASSERT_TRUE(frame);
    const auto written = writer.write_frame(*frame);
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(), std::errc::broken_pipe);
}

TEST_F(FifoTest, PartialFrameTimesOut) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    // Opened like the server's main FIFO: blocking, and never at end of stream.
    auto reader = Fifo::open(path_, O_RDWR);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY);
    ASSERT_TRUE(writer);
    // len promises 16 bytes after it; only the type comes, then nothing.
    ASSERT_TRUE(writer->write_frame(bytes_of({0x10, 0x00, 0x00, 0x00, 0x01})));

    const auto start = std::chrono::steady_clock::now();
    const auto received = reader->read_frame(100ms);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ASSERT_FALSE(received);
    EXPECT_EQ(received.error(), std::errc::timed_out);
    EXPECT_GE(elapsed, 100ms);
    EXPECT_LT(elapsed, 1s);
}

TEST_F(FifoTest, WholeFrameWithinDeadlineIsRead) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDWR);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY);
    ASSERT_TRUE(writer);
    const auto frame = bytes_of({0x01, 0x00, 0x00, 0x00, 0x01});
    ASSERT_TRUE(writer->write_frame(frame));

    const auto received = reader->read_frame(100ms);
    ASSERT_TRUE(received);
    ASSERT_TRUE(*received);
    EXPECT_EQ(**received, frame);
}

TEST_F(FifoTest, ReadWithoutTimeoutWaitsForLateFrame) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDWR);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY);
    ASSERT_TRUE(writer);
    const auto frame = bytes_of({0x01, 0x00, 0x00, 0x00, 0x01});

    // Without a timeout, read_frame() must wait however long the frame takes, as the client does
    // for its reply. A deadline left on by mistake would fail at once with timed_out.
    std::expected<void, std::error_code> written;
    std::jthread late_writer{[&] {
        std::this_thread::sleep_for(200ms);
        written = writer->write_frame(frame);
    }};

    const auto received = reader->read_frame();
    late_writer.join();
    ASSERT_TRUE(written);
    ASSERT_TRUE(received);
    ASSERT_TRUE(*received);
    EXPECT_EQ(**received, frame);
}

// The server's main FIFO is blocking (O_RDWR); discarding must still return once it is empty.
TEST_F(FifoTest, DiscardWaitingEmptiesTheFifoWithoutBlocking) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDWR);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY);
    ASSERT_TRUE(writer);

    const std::vector<std::byte> junk(5000, std::byte{0xff});
    ASSERT_TRUE(writer->write_frame(std::span{junk}.first(kMaxFrameSize)));
    ASSERT_TRUE(writer->write_frame(std::span{junk}.subspan(kMaxFrameSize)));

    const auto discarded = reader->discard_waiting();
    ASSERT_TRUE(discarded);
    EXPECT_EQ(*discarded, junk.size());

    const auto nothing = reader->discard_waiting();
    ASSERT_TRUE(nothing);
    EXPECT_EQ(*nothing, 0u);
}

// A consumer that stopped reading: the server gives up on it instead of waiting forever (ADR 0006).
TEST_F(FifoTest, WriteToFullFifoTimesOut) {
    ::signal(SIGPIPE, SIG_IGN);
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    // Opened as the server opens a consumer FIFO: a deadline needs a non-blocking end.
    auto writer = Fifo::open(path_, O_WRONLY | O_NONBLOCK);
    ASSERT_TRUE(writer);
    const int filler = fill_until_full();
    const auto frame = encode_frame(MessageType::Deliver, std::vector<std::byte>(kMaxPayloadSize));
    ASSERT_TRUE(frame);

    const auto start = std::chrono::steady_clock::now();
    const auto written = writer->write_frame(*frame, 100ms);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ::close(filler);
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(), std::errc::timed_out);
    EXPECT_GE(elapsed, 100ms);
    EXPECT_LT(elapsed, 1s);
}

// On macOS poll() reports room as soon as a few bytes are free, but write() refuses anything larger
// than that room: the deadline must hold although every poll() says "ready".
TEST_F(FifoTest, WriteToAlmostFullFifoTimesOut) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    const auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY | O_NONBLOCK);
    ASSERT_TRUE(writer);
    const int filler = fill_until_full();
    make_room(kAFewBytes);
    const auto frame = encode_frame(MessageType::Deliver, std::vector<std::byte>(100));
    ASSERT_TRUE(frame);

    const auto start = std::chrono::steady_clock::now();
    const auto written = writer->write_frame(*frame, 100ms);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ::close(filler);
    ASSERT_FALSE(written);
    EXPECT_EQ(written.error(), std::errc::timed_out);
    EXPECT_GE(elapsed, 100ms);
    EXPECT_LT(elapsed, 1s);
}

TEST_F(FifoTest, WriteToAlmostFullFifoGoesOnWhenThereIsRoom) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY | O_NONBLOCK);
    ASSERT_TRUE(writer);
    const int filler = fill_until_full();
    make_room(kAFewBytes);
    const auto frame = encode_frame(MessageType::Deliver, std::vector<std::byte>(100));
    ASSERT_TRUE(frame);

    std::jthread late_reader{[&] {
        std::this_thread::sleep_for(100ms);
        (void)reader->discard_waiting();
    }};
    const auto written = writer->write_frame(*frame, 2s);
    late_reader.join();
    ::close(filler);
    EXPECT_TRUE(written);
}

TEST_F(FifoTest, FrameWithDeadlineIsWrittenWhole) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY | O_NONBLOCK);
    ASSERT_TRUE(writer);
    // Larger than PIPE_BUF on macOS, so it may go in several write() calls.
    const auto frame = encode_frame(MessageType::Deliver, std::vector<std::byte>(kMaxPayloadSize));
    ASSERT_TRUE(frame);

    ASSERT_TRUE(writer->write_frame(*frame, 100ms));
    const auto received = reader->read_frame();
    ASSERT_TRUE(received);
    ASSERT_TRUE(*received);
    EXPECT_EQ(**received, *frame);
}

TEST_F(FifoTest, WriteWithoutTimeoutWaitsForRoom) {
    const auto node = FifoNode::create(path_);
    ASSERT_TRUE(node);
    auto reader = Fifo::open(path_, O_RDONLY | O_NONBLOCK);
    ASSERT_TRUE(reader);
    auto writer = Fifo::open(path_, O_WRONLY | O_NONBLOCK);
    ASSERT_TRUE(writer);
    const int filler = fill_until_full();
    const auto frame = encode_frame(MessageType::Deliver, std::vector<std::byte>(kMaxPayloadSize));
    ASSERT_TRUE(frame);

    // Without a timeout, write_frame() must wait until the reader makes room, as before.
    // The reader's bytes are thrown away; only whether the write finishes is checked.
    std::jthread late_reader{[&] {
        std::this_thread::sleep_for(200ms);
        (void)reader->discard_waiting();
    }};

    const auto start = std::chrono::steady_clock::now();
    const auto written = writer->write_frame(*frame);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    late_reader.join();
    ::close(filler);
    EXPECT_TRUE(written);
    EXPECT_GE(elapsed, 200ms);
}

