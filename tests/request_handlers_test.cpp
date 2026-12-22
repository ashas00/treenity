#include <gtest/gtest.h>

import std;
import message_codec;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_handlers;
import request_messages;
import topic;
import topic_log;

namespace {

Reply create(TopicRegistry& topics, std::string name) {
    return handle_request(CreateRequest{.client_pid = 1, .topic = std::move(name)}, topics);
}

Reply list(TopicRegistry& topics) {
    return handle_request(ListRequest{.client_pid = 1}, topics);
}

Reply open_producer(TopicRegistry& topics, std::string topic) {
    return handle_request(ProduceOpenRequest{.client_pid = 1, .topic = std::move(topic)}, topics);
}

Reply produce(TopicRegistry& topics, std::string topic, std::vector<std::byte> key,
              std::vector<std::byte> value) {
    return handle_request(ProduceRequest{.client_pid = 1,
                                         .topic = std::move(topic),
                                         .key = std::move(key),
                                         .value = std::move(value)},
                          topics);
}

std::vector<std::byte> bytes(std::string_view text) {
    std::vector<std::byte> result;
    for (const char c : text) {
        result.push_back(static_cast<std::byte>(c));
    }
    return result;
}

// The error code of a reply, or nothing if it is not an ERR.
std::optional<ErrorType> error_code(const Reply& reply) {
    if (const auto* error = std::get_if<ErrReply>(&reply)) {
        return error->code;
    }
    return std::nullopt;
}

}  // namespace

TEST(RequestHandlersTest, CreateAddsTheTopic) {
    TopicRegistry topics;
    EXPECT_EQ(create(topics, "user_events"), Reply{OkReply{}});
    EXPECT_NE(topics.find("user_events"), nullptr);
}

TEST(RequestHandlersTest, CreateOfExistingTopicGivesTopicExists) {
    TopicRegistry topics;
    (void)create(topics, "orders");

    const Reply reply = create(topics, "orders");
    EXPECT_EQ(error_code(reply), ErrorType::TopicExists);
    EXPECT_EQ(topics.names(), std::vector<std::string>{"orders"});
}

// Names become FIFO paths, so the server checks them as well as the client (PROTOCOL.md section 1).
TEST(RequestHandlersTest, CreateWithInvalidNameGivesBadRequest) {
    TopicRegistry topics;
    const std::vector<std::string> names{"", std::string(33, 'a'), "a/b", "a@b", "a b"};
    for (const std::string& name : names) {
        EXPECT_EQ(error_code(create(topics, name)), ErrorType::BadRequest) << "name '" << name << "'";
    }
    EXPECT_TRUE(topics.names().empty());
}

TEST(RequestHandlersTest, CreateAcceptsTheLongestName) {
    TopicRegistry topics;
    EXPECT_EQ(create(topics, std::string(32, 'a')), Reply{OkReply{}});
}

TEST(RequestHandlersTest, ListOfNoTopicsIsEmpty) {
    TopicRegistry topics;
    EXPECT_EQ(list(topics), Reply{TopicsReply{}});
}

TEST(RequestHandlersTest, ListKeepsCreationOrder) {
    TopicRegistry topics;
    (void)create(topics, "user_events");
    (void)create(topics, "orders");
    (void)create(topics, "audit");
    EXPECT_EQ(list(topics), (Reply{TopicsReply{{"user_events", "orders", "audit"}}}));
}

TEST(RequestHandlersTest, ProduceOpenOfExistingTopicGivesOk) {
    TopicRegistry topics;
    (void)create(topics, "orders");
    EXPECT_EQ(open_producer(topics, "orders"), Reply{OkReply{}});
}

TEST(RequestHandlersTest, ProduceOpenOfMissingTopicGivesTopicNotFound) {
    TopicRegistry topics;
    EXPECT_EQ(error_code(open_producer(topics, "orders")), ErrorType::TopicNotFound);
    EXPECT_TRUE(topics.names().empty());
}

TEST(RequestHandlersTest, ProducedMessagesGetConsecutiveOffsetsInSendOrder) {
    TopicRegistry topics;
    (void)create(topics, "orders");
    const std::vector<std::string> values{"first", "second", "third"};
    for (const std::string& value : values) {
        EXPECT_EQ(produce(topics, "orders", bytes("key"), bytes(value)), Reply{OkReply{}});
    }

    Topic* topic = topics.find("orders");
    ASSERT_NE(topic, nullptr);
    topic->stop();  // The thread has stored everything queued before, and the log can be read.
    ASSERT_EQ(topic->log().size(), values.size());
    for (std::uint32_t offset = 0; offset < values.size(); ++offset) {
        const auto message = topic->log().read(offset);
        ASSERT_TRUE(message);
        EXPECT_EQ(message->offset, offset);
        EXPECT_EQ(message->key, bytes("key"));
        EXPECT_EQ(message->value, bytes(values[offset]));
    }
}

TEST(RequestHandlersTest, ProduceGoesOnlyToItsTopic) {
    TopicRegistry topics;
    (void)create(topics, "orders");
    (void)create(topics, "audit");
    (void)produce(topics, "audit", bytes("key"), bytes("value"));

    for (const auto& [name, size] : {std::pair{"orders", 0u}, std::pair{"audit", 1u}}) {
        Topic* topic = topics.find(name);
        ASSERT_NE(topic, nullptr);
        topic->stop();
        EXPECT_EQ(topic->log().size(), size) << name;
    }
}

TEST(RequestHandlersTest, ProduceToMissingTopicGivesTopicNotFound) {
    TopicRegistry topics;
    EXPECT_EQ(error_code(produce(topics, "orders", bytes("key"), bytes("value"))),
              ErrorType::TopicNotFound);
    // Also when the message is too large: the topic is checked first.
    EXPECT_EQ(error_code(produce(topics, "orders", {}, std::vector<std::byte>(kMaxRecordSize + 1))),
              ErrorType::TopicNotFound);
}

// The limit is on key and value together, wherever the bytes are.
TEST(RequestHandlersTest, ProduceTakesUpToTheRecordLimit) {
    TopicRegistry topics;
    (void)create(topics, "orders");
    const std::vector<std::byte> key(24);
    EXPECT_EQ(produce(topics, "orders", key, std::vector<std::byte>(kMaxRecordSize - key.size())),
              Reply{OkReply{}});
    EXPECT_EQ(produce(topics, "orders", std::vector<std::byte>(kMaxRecordSize), {}), Reply{OkReply{}});

    EXPECT_EQ(error_code(produce(topics, "orders", key,
                                 std::vector<std::byte>(kMaxRecordSize - key.size() + 1))),
              ErrorType::TooLarge);
    EXPECT_EQ(error_code(produce(topics, "orders", std::vector<std::byte>(kMaxRecordSize + 1), {})),
              ErrorType::TooLarge);

    Topic* topic = topics.find("orders");
    ASSERT_NE(topic, nullptr);
    topic->stop();
    EXPECT_EQ(topic->log().size(), 2u);  // The refused messages were not stored.
}

TEST(RequestHandlersTest, OtherRequestsGetBadRequestForNow) {
    TopicRegistry topics;
    (void)create(topics, "orders");
    const std::vector<Request> requests{
        InfoRequest{.client_pid = 1, .subscriber = "client0"},
        SubscribeRequest{.client_pid = 1, .topic = "orders", .subscriber = "client0", .prefix = "",
                         .offset = std::nullopt},
        ReadyRequest{.client_pid = 1, .subscriber = "client0"},
    };
    for (const Request& request : requests) {
        EXPECT_EQ(error_code(handle_request(request, topics)), ErrorType::BadRequest)
            << "request type " << request.index();
    }
}

// The loop sends whatever comes back here, so every reply must fit in one frame, also with the
// longest topic name in the message.
TEST(RequestHandlersTest, EveryReplyEncodes) {
    TopicRegistry topics;
    const std::string longest(32, 'a');
    const std::vector<Reply> replies{
        create(topics, longest),
        create(topics, longest),
        create(topics, std::string(4000, '/')),
        list(topics),
        open_producer(topics, std::string(4000, '/')),
        produce(topics, std::string(3000, '/'), {}, {}),
        produce(topics, longest, {}, std::vector<std::byte>(kMaxRecordSize + 1)),
        handle_request(InfoRequest{.client_pid = 1, .subscriber = "client0"}, topics),
    };
    for (const Reply& reply : replies) {
        EXPECT_TRUE(encode(reply).has_value()) << "reply type " << reply.index();
    }
}
