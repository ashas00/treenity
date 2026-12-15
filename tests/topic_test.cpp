#include <fcntl.h>
#include <gtest/gtest.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

import std;
import delivery_messages;
import fifo;
import message_codec;
import protocol_types;
import topic;

namespace {

std::vector<std::byte> bytes(std::string_view text) {
    std::vector<std::byte> result;
    for (const char c : text) {
        result.push_back(static_cast<std::byte>(c));
    }
    return result;
}

using namespace std::chrono_literals;

// Everything a consumer read, in order, up to SHUTDOWN or the end of the stream.
struct Received {
    std::vector<std::uint32_t> offsets;
    std::vector<std::vector<std::byte>> keys;
    bool shutdown = false;
};

// One consumer FIFO in the test's directory, opened at both ends like at READY: the reader as the
// consumer opens it, the writer as the server does, to hand to Topic::attach.
struct TestConsumer {
    FifoNode node;
    Fifo reader;
    Fifo writer;
};

class ConsumerTest : public testing::Test {
protected:
    void SetUp() override {
        // As the server does: a consumer that is gone shows up as EPIPE, not a fatal signal.
        ::signal(SIGPIPE, SIG_IGN);
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_topic.XXXXXX").string();
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern;
    }

    void TearDown() override { std::filesystem::remove_all(directory_); }

    TestConsumer connect(const std::string& name) {
        auto node = FifoNode::create((directory_ / name).string());
        if (!node) {
            throw std::runtime_error{"cannot create the consumer FIFO"};
        }
        auto reader = Fifo::open(node->path(), O_RDONLY | O_NONBLOCK);
        auto writer = Fifo::open(node->path(), O_WRONLY | O_NONBLOCK);
        if (!reader || !writer) {
            throw std::runtime_error{"cannot open the consumer FIFO"};
        }
        return {std::move(*node), std::move(*reader), std::move(*writer)};
    }

    // Reads in the background while the test works, so a full FIFO never holds up the topic.
    static std::future<Received> read_in_background(Fifo& reader) {
        return std::async(std::launch::async, [&reader] {
            Received received;
            // A gap this long means the topic sends nothing more: the test then fails on what came.
            // It also ends a stream closed without SHUTDOWN: on macOS poll() does not report that
            // every writer has closed a FIFO, so wait_readable() times out instead.
            while (reader.wait_readable(2s).value_or(false)) {
                const auto frame = reader.read_frame();
                if (!frame || !*frame) {
                    break;
                }
                const auto delivery = decode_delivery(**frame);
                if (!delivery || std::holds_alternative<ShutdownMessage>(*delivery)) {
                    received.shutdown = delivery.has_value();
                    break;
                }
                const auto& message = std::get<DeliverMessage>(*delivery);
                received.offsets.push_back(message.offset);
                received.keys.push_back(message.key);
            }
            return received;
        });
    }

    std::filesystem::path directory_;
};

}  // namespace

// One producer's messages are stored in the order sent (subject VIII.5, M3 exit criterion).
TEST(TopicTest, AppendsGetConsecutiveOffsetsInSendOrder) {
    constexpr std::uint32_t kMessages = 1000;
    Topic topic{"orders"};
    for (std::uint32_t i = 0; i < kMessages; ++i) {
        topic.append(bytes("key"), bytes(std::to_string(i)));
    }
    topic.stop();

    ASSERT_EQ(topic.log().size(), kMessages);
    for (std::uint32_t i = 0; i < kMessages; ++i) {
        const auto message = topic.log().read(i);
        ASSERT_TRUE(message.has_value());
        EXPECT_EQ(message->offset, i);
        EXPECT_EQ(message->value, bytes(std::to_string(i)));
    }
}

TEST(TopicTest, StopTwiceIsFine) {
    Topic topic{"orders"};
    topic.append(bytes("key"), bytes("value"));
    topic.stop();
    topic.stop();
    EXPECT_EQ(topic.log().size(), 1u);
}

// Without stop() the destructor must still end the thread; a thread left running would make
// std::thread's destructor call std::terminate, and a missing stop command would hang here.
TEST(TopicTest, DestroyingARunningTopicStopsItsThread) {
    {
        Topic topic{"orders"};
        topic.append(bytes("key"), bytes("value"));
    }
    SUCCEED();
}

TEST(TopicRegistryTest, CreatingAnExistingTopicFails) {
    TopicRegistry registry;
    ASSERT_TRUE(registry.create("orders").has_value());

    const auto again = registry.create("orders");
    ASSERT_FALSE(again.has_value());
    EXPECT_EQ(again.error(), ErrorType::TopicExists);
    EXPECT_EQ(registry.names().size(), 1u);
}

TEST(TopicRegistryTest, FindReturnsTheCreatedTopic) {
    TopicRegistry registry;
    const auto created = registry.create("orders");
    ASSERT_TRUE(created.has_value());

    EXPECT_EQ(registry.find("orders"), *created);
    EXPECT_EQ(registry.find("missing"), nullptr);
}

// A pointer from create() must survive later creates, which grow the vector.
TEST(TopicRegistryTest, TopicsStayInPlaceWhenMoreAreCreated) {
    TopicRegistry registry;
    Topic* first = *registry.create("first");
    for (int i = 0; i < 100; ++i) {
        (void)registry.create("topic" + std::to_string(i));
    }
    EXPECT_EQ(registry.find("first"), first);
    EXPECT_EQ(first->name(), "first");
}

// Three names, not alphabetical: two could be in the right order by chance.
TEST(TopicRegistryTest, NamesKeepCreationOrder) {
    TopicRegistry registry;
    (void)registry.create("user_events");
    (void)registry.create("orders");
    (void)registry.create("alpha");
    EXPECT_EQ(registry.names(), (std::vector<std::string>{"user_events", "orders", "alpha"}));
}

TEST(TopicRegistryTest, NamesOfAnEmptyRegistryIsEmpty) {
    const TopicRegistry registry;
    EXPECT_TRUE(registry.names().empty());
}

TEST_F(ConsumerTest, ConsumerGetsOnlyMatchingMessagesInOffsetOrder) {
    Topic topic{"events"};
    auto consumer = connect("users");
    auto received = read_in_background(consumer.reader);
    topic.attach("users", std::move(consumer.writer), bytes("user_"), 0);

    topic.append(bytes("user_1"), bytes("a"));
    topic.append(bytes("order_1"), bytes("b"));
    topic.append(bytes("user_2"), bytes("c"));
    // A key shorter than the prefix does not match it.
    topic.append(bytes("user"), bytes("d"));
    topic.stop();

    const Received got = received.get();
    EXPECT_EQ(got.offsets, (std::vector<std::uint32_t>{0, 2}));
    EXPECT_EQ(got.keys, (std::vector{bytes("user_1"), bytes("user_2")}));
    EXPECT_TRUE(got.shutdown);
}

TEST_F(ConsumerTest, CatchesUpFromItsStartOffsetThenGetsNewMessages) {
    Topic topic{"events"};
    for (int i = 0; i < 4; ++i) {
        topic.append(bytes("key"), bytes("old"));
    }
    auto consumer = connect("late");
    auto received = read_in_background(consumer.reader);
    topic.attach("late", std::move(consumer.writer), {}, 2);
    topic.append(bytes("key"), bytes("new"));
    topic.append(bytes("key"), bytes("new"));
    topic.stop();

    EXPECT_EQ(received.get().offsets, (std::vector<std::uint32_t>{2, 3, 4, 5}));
}

// --offset may point past the end of the log: the messages before it were not asked for.
TEST_F(ConsumerTest, StartOffsetPastTheEndSkipsTheMessagesBeforeIt) {
    Topic topic{"events"};
    topic.append(bytes("key"), bytes("0"));
    topic.append(bytes("key"), bytes("1"));
    auto consumer = connect("ahead");
    auto received = read_in_background(consumer.reader);
    topic.attach("ahead", std::move(consumer.writer), {}, 4);
    for (int i = 2; i <= 5; ++i) {
        topic.append(bytes("key"), bytes(std::to_string(i)));
    }
    topic.stop();

    EXPECT_EQ(received.get().offsets, (std::vector<std::uint32_t>{4, 5}));
}

// ADR 0006: catching up and appending run on one thread, so a consumer attached while messages
// keep coming gets each offset once, in order, with no gap where the two meet.
TEST_F(ConsumerTest, AttachWhileAppendingDeliversEachOffsetOnceInOrder) {
    constexpr std::uint32_t kMessages = 500;
    Topic topic{"events"};
    auto consumer = connect("racer");
    auto received = read_in_background(consumer.reader);
    {
        std::jthread producer{[&topic] {
            for (std::uint32_t i = 0; i < kMessages; ++i) {
                topic.append(bytes("key"), bytes(std::to_string(i)));
            }
        }};
        topic.attach("racer", std::move(consumer.writer), {}, 0);
    }
    topic.stop();

    std::vector<std::uint32_t> expected(kMessages);
    std::ranges::iota(expected, 0u);
    EXPECT_EQ(received.get().offsets, expected);
}

TEST_F(ConsumerTest, ConsumerWhoseReaderIsGoneIsDroppedAndOthersStillReceive) {
    Topic topic{"events"};
    auto gone = connect("gone");
    auto alive = connect("alive");
    auto received = read_in_background(alive.reader);
    topic.attach("gone", std::move(gone.writer), {}, 0);
    topic.attach("alive", std::move(alive.writer), {}, 0);
    { const Fifo closed = std::move(gone.reader); }

    topic.append(bytes("key"), bytes("0"));
    topic.append(bytes("key"), bytes("1"));
    topic.stop();

    EXPECT_EQ(received.get().offsets, (std::vector<std::uint32_t>{0, 1}));
    EXPECT_EQ(topic.take_dropped(), (std::vector<std::string>{"gone"}));
    EXPECT_TRUE(topic.take_dropped().empty());
}

// A consumer that stopped reading costs its topic at most kDeliverTimeout, then is dropped.
TEST_F(ConsumerTest, ConsumerThatStopsReadingIsDroppedAfterTheDeadline) {
    Topic topic{"events"};
    auto stuck = connect("stuck");
    auto alive = connect("alive");
    auto received = read_in_background(alive.reader);
    // Fill the stuck consumer's FIFO through an end of the test's own; its reader never reads.
    const int filler = ::open(stuck.node.path().c_str(), O_WRONLY | O_NONBLOCK);
    ASSERT_NE(filler, -1);
    for (const std::size_t chunk : {std::size_t{4096}, std::size_t{1}}) {
        const std::vector<char> filling(chunk, 'x');
        while (::write(filler, filling.data(), filling.size()) > 0) {
        }
    }
    topic.attach("stuck", std::move(stuck.writer), {}, 0);
    topic.attach("alive", std::move(alive.writer), {}, 0);

    const auto start = std::chrono::steady_clock::now();
    topic.append(bytes("key"), bytes("0"));
    topic.stop();
    const auto elapsed = std::chrono::steady_clock::now() - start;
    ::close(filler);

    EXPECT_EQ(received.get().offsets, (std::vector<std::uint32_t>{0}));
    EXPECT_EQ(topic.take_dropped(), (std::vector<std::string>{"stuck"}));
    EXPECT_GE(elapsed, 1s);
    EXPECT_LT(elapsed, 3s);
}

TEST_F(ConsumerTest, DetachedConsumerGetsNothingMore) {
    Topic topic{"events"};
    auto consumer = connect("leaving");
    auto received = read_in_background(consumer.reader);
    topic.attach("leaving", std::move(consumer.writer), {}, 0);
    topic.append(bytes("key"), bytes("0"));
    topic.detach("leaving");
    topic.append(bytes("key"), bytes("1"));
    topic.stop();

    // Its FIFO is closed at detach: the stream ends without SHUTDOWN.
    const Received got = received.get();
    EXPECT_EQ(got.offsets, (std::vector<std::uint32_t>{0}));
    EXPECT_FALSE(got.shutdown);
    EXPECT_TRUE(topic.take_dropped().empty());
}

// ADR 0006, "Re-subscribing a name": a topic never holds two consumers under one name.
TEST_F(ConsumerTest, AttachReplacesAConsumerWithTheSameName) {
    Topic topic{"events"};
    auto old_consumer = connect("old");
    auto new_consumer = connect("new");
    auto old_received = read_in_background(old_consumer.reader);
    auto new_received = read_in_background(new_consumer.reader);
    topic.attach("same", std::move(old_consumer.writer), {}, 0);
    topic.attach("same", std::move(new_consumer.writer), {}, 0);
    topic.append(bytes("key"), bytes("0"));
    topic.stop();

    const Received old_got = old_received.get();
    EXPECT_TRUE(old_got.offsets.empty());
    EXPECT_FALSE(old_got.shutdown);
    const Received new_got = new_received.get();
    EXPECT_EQ(new_got.offsets, (std::vector<std::uint32_t>{0}));
    EXPECT_TRUE(new_got.shutdown);
    EXPECT_TRUE(topic.take_dropped().empty());
}

