// The produce command (subject VIII.1; PROTOCOL.md section 4, "Produce"): sends the records of its
// input one by one, each only after the server has confirmed the one before.
export module producer;

import std;
import arguments;
import client_request;
import exit_codes;
import record_reader;
import reply_messages;
import request_messages;
import stop_signal;

namespace {

std::expected<void, ClientFailure> confirmed(const Reply& reply) {
    if (!std::holds_alternative<OkReply>(reply)) {
        return refused(reply);
    }
    return {};
}

}  // namespace

// Returns once the input has ended or a signal came, and every message sent is confirmed.
export [[nodiscard]] std::expected<void, ClientFailure> run_produce(std::string_view ipc,
                                                                    std::uint32_t client_pid,
                                                                    const ProduceCommand& command,
                                                                    std::istream& input) {
    // A missing topic is found here, before anything is read from the input.
    const auto opened =
        send_with_reply(ipc, ProduceOpenRequest{client_pid, command.topic}, OnStop::WaitForReply)
            .and_then(confirmed);
    if (!opened) {
        return opened;
    }

    RecordReader reader{input, command.raw};
    while (true) {
        auto record = reader.next();
        // Before the record is looked at: a signal ends the input too, so it may be cut short.
        if (stop_requested()) {
            return {};
        }
        if (!record) {
            return std::unexpected{ClientFailure{ExitCode::InvalidInput, std::move(record.error())}};
        }
        if (!*record) {
            return {};
        }
        const auto reply = send_with_reply(
            ipc,
            ProduceRequest{client_pid, command.topic, std::move((*record)->key), std::move((*record)->value)},
            OnStop::WaitForReply);
        if (!reply) {
            // The server has answered before, so if it cannot be reached now, it is gone: a server
            // disconnection (3), not the failed connection (1) that send_with_reply reports.
            return std::unexpected{ClientFailure{ExitCode::ServerFailure, reply.error().message}};
        }
        if (const auto stored = confirmed(*reply); !stored) {
            return stored;
        }
    }
}
