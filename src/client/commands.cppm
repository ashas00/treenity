// The management commands create and list (subject VIII.3): one request each, and what the client
// prints for its reply.
export module commands;

import std;
import arguments;
import client_request;
import exit_codes;
import reply_messages;
import request_messages;

namespace {

// Every reply but the one the command waits for: an ERR carries its own exit code, any other
// type means the server broke the protocol.
std::unexpected<ClientFailure> refused(const Reply& reply) {
    if (const auto* error = std::get_if<ErrReply>(&reply)) {
        return std::unexpected{ClientFailure{exit_code_for(error->code), error->message}};
    }
    return std::unexpected{ClientFailure{ExitCode::ServerFailure, "unexpected reply from the server"}};
}

}  // namespace

// The line for stdout, or why the command failed. Apart from the exchange, so it is tested
// without a server.
export [[nodiscard]] std::expected<std::string, ClientFailure> create_output(const Reply& reply) {
    if (!std::holds_alternative<OkReply>(reply)) {
        return refused(reply);
    }
    return "topic created";
}

export [[nodiscard]] std::expected<std::string, ClientFailure> list_output(const Reply& reply) {
    const auto* topics = std::get_if<TopicsReply>(&reply);
    if (topics == nullptr) {
        return refused(reply);
    }
    return topics->topics | std::views::join_with(',') | std::ranges::to<std::string>();
}

export [[nodiscard]] std::expected<std::string, ClientFailure> run_create(std::string_view ipc,
                                                                          std::uint32_t client_pid,
                                                                          const CreateCommand& command) {
    return send_with_reply(ipc, CreateRequest{client_pid, command.topic}).and_then(create_output);
}

export [[nodiscard]] std::expected<std::string, ClientFailure> run_list(std::string_view ipc,
                                                                        std::uint32_t client_pid) {
    return send_with_reply(ipc, ListRequest{client_pid}).and_then(list_output);
}
