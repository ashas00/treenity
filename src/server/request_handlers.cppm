// The server's answer to each request (PROTOCOL.md section 3). The request loop (#47) reads the
// frame and writes the reply; the decision is here, in plain functions, so it is tested without
// any FIFO.
export module request_handlers;

import std;
import name_validation;
import protocol_types;
import reply_messages;
import request_messages;
import topic_log;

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

}  // namespace

// COMMIT and DISCONNECT get a reply here too, but the loop sends none (expects_reply).
export [[nodiscard]] Reply handle_request(const Request& request, TopicRegistry& topics) {
    if (const auto* create = std::get_if<CreateRequest>(&request)) {
        return handle_create(*create, topics);
    }
    if (std::holds_alternative<ListRequest>(request)) {
        return TopicsReply{topics.names()};
    }
    // The other requests come with the produce (M3) and subscribe (M4) handlers.
    return ErrReply{ErrorType::BadRequest, "request not implemented yet"};
}
