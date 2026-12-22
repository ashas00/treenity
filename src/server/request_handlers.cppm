// The server's answer to each request (PROTOCOL.md section 3). The request loop (#47) reads the
// frame and writes the reply; the decision is here, in plain functions, so it is tested without
// any FIFO.
export module request_handlers;

import std;
import name_validation;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_messages;
import topic;

namespace {

Reply handle_create(const CreateRequest& request, TopicRegistry& topics) {
    // The name is not echoed: it may be any bytes, up to a whole frame long.
    if (!is_valid_name(request.topic)) {
        return ErrReply{ErrorType::BadRequest, "invalid topic name"};
    }
    if (const auto created = topics.create(request.topic); !created) {
        return ErrReply{created.error(), std::format("topic '{}' already exists", request.topic)};
    }
    return OkReply{};
}

// The name is not echoed, as in handle_create: a name that is not found may be any bytes.
ErrReply topic_not_found() {
    return ErrReply{ErrorType::TopicNotFound, "no such topic"};
}

Reply handle_produce_open(const ProduceOpenRequest& request, const TopicRegistry& topics) {
    if (topics.find(request.topic) == nullptr) {
        return topic_not_found();
    }
    return OkReply{};
}

// OK means that the message is queued, not that it was delivered: a slow consumer keeps only its
// topic's thread busy, never the producer (ADR 0006).
Reply handle_produce(const ProduceRequest& request, const TopicRegistry& topics) {
    Topic* topic = topics.find(request.topic);
    if (topic == nullptr) {
        return topic_not_found();
    }
    if (request.key.size() + request.value.size() > kMaxRecordSize) {
        return ErrReply{ErrorType::TooLarge,
                        std::format("key and value are over {} bytes together", kMaxRecordSize)};
    }
    topic->append(request.key, request.value);
    return OkReply{};
}

}  // namespace

// COMMIT and DISCONNECT get a reply here too, but the loop sends none (expects_reply).
export [[nodiscard]] Reply handle_request(const Request& request, TopicRegistry& topics) {
    if (const auto* create = std::get_if<CreateRequest>(&request)) {
        return handle_create(*create, topics);
    }
    if (std::holds_alternative<ListRequest>(request)) {
        return TopicsReply{topics.names()};
    }
    if (const auto* open = std::get_if<ProduceOpenRequest>(&request)) {
        return handle_produce_open(*open, topics);
    }
    if (const auto* produce = std::get_if<ProduceRequest>(&request)) {
        return handle_produce(*produce, topics);
    }
    // The other requests come with the subscribe handlers (M4).
    return ErrReply{ErrorType::BadRequest, "request not implemented yet"};
}
