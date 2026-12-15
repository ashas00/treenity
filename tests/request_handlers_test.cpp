#include <gtest/gtest.h>

import std;
import message_codec;
import protocol_types;
import reply_messages;
import request_handlers;
import request_messages;
import topic_log;

namespace {

Reply create(TopicRegistry& topics, std::string name) {
    return handle_request(CreateRequest{.client_pid = 1, .topic = std::move(name)}, topics);
}

Reply list(TopicRegistry& topics) {
    return handle_request(ListRequest{.client_pid = 1}, topics);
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

TEST(RequestHandlersTest, OtherRequestsGetBadRequestForNow) {
    TopicRegistry topics;
    (void)create(topics, "orders");
    const std::vector<Request> requests{
        InfoRequest{.client_pid = 1, .subscriber = "client0"},
        ProduceOpenRequest{.client_pid = 1, .topic = "orders"},
        ProduceRequest{.client_pid = 1, .topic = "orders", .key = {}, .value = {}},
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
        handle_request(InfoRequest{.client_pid = 1, .subscriber = "client0"}, topics),
    };
    for (const Reply& reply : replies) {
        EXPECT_TRUE(encode(reply).has_value()) << "reply type " << reply.index();
    }
}
