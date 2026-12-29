// One request from a client to the server, with or without its reply (PROTOCOL.md section 4,
// "Request with a reply"). Every client mode is built on it: create, list, info, produce, subscribe.
module;

#include <fcntl.h>

export module client_request;

import std;
import exit_codes;
import fifo;
import ipc_paths;
import message_codec;
import protocol_constants;
import reply_messages;
import request_lock;
import request_messages;
import stop_signal;

// Why the client stops: the exit code and the line it writes to stderr (PROTOCOL.md section 4,
// "Client exit codes").
export struct ClientFailure {
    ExitCode exit_code;
    std::string message;
};

// What SIGINT or SIGTERM does while a client waits for its reply (PROTOCOL.md section 4).
export enum class OnStop {
    GiveUp,        // the client fails at once: the server never confirmed the request
    WaitForReply,  // a producer still learns whether its last message was stored
};

namespace {

std::unexpected<ClientFailure> failure(ExitCode exit_code, std::string message) {
    return std::unexpected{ClientFailure{exit_code, std::move(message)}};
}

std::uint32_t sender_pid(const Request& request) {
    return std::visit([](const auto& message) { return message.client_pid; }, request);
}

// A missing path or one that is not a FIFO means no server was ever there: a connection failure.
// Checked before anything is opened, as a regular file would open and take the request.
std::expected<void, ClientFailure> check_server(std::string_view ipc) {
    std::error_code error;
    if (std::filesystem::status(main_path(ipc), error).type() != std::filesystem::file_type::fifo) {
        return failure(ExitCode::InvalidInput, std::format("no server at '{}'", ipc));
    }
    return {};
}

// Writes one request to the main FIFO under the request lock (PROTOCOL.md section 2). Gives up
// after kReplyTimeout: a server that hangs lets the FIFO fill up, and then neither the write nor
// the lock of the client that is writing would ever come through.
std::expected<void, ClientFailure> write_request(std::string_view ipc, const Request& request) {
    const auto frame = encode(request);
    if (!frame) {
        return failure(ExitCode::InvalidInput, "the request does not fit in a frame");
    }
    // Non-blocking, so that a FIFO nobody reads fails at once with ENXIO instead of hanging.
    auto main_fifo = Fifo::open(main_path(ipc), O_WRONLY | O_NONBLOCK);
    if (!main_fifo) {
        return failure(ExitCode::InvalidInput,
                       std::format("no server at '{}': {}", ipc, main_fifo.error().message()));
    }
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + kReplyTimeout;
    const auto lock = RequestLock::acquire(lock_path(ipc), kReplyTimeout);
    if (!lock && lock.error() == std::errc::timed_out) {
        return failure(ExitCode::ServerFailure, "cannot send the request: the server is not reading");
    }
    if (!lock) {
        return failure(ExitCode::InvalidInput,
                       std::format("no server at '{}': {}", ipc, lock.error().message()));
    }
    // The server was reached, so from here on a failure is a communication error.
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
    if (const auto written = main_fifo->write_frame(*frame, left); !written) {
        return failure(ExitCode::ServerFailure,
                       std::format("cannot send the request: {}", written.error().message()));
    }
    return {};
}

// Waits until the reply starts to arrive. SIGINT and SIGTERM only set a flag (stop_signal), so the
// wait is cut into short ones to notice it; returning is what removes the reply FIFO.
std::expected<void, ClientFailure> wait_for_reply(Fifo& reply_fifo, OnStop on_stop) {
    const auto deadline = std::chrono::steady_clock::now() + kReplyTimeout;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto readable = reply_fifo.wait_readable(kStopCheckInterval);
        if (!readable) {
            return failure(ExitCode::ServerFailure,
                           std::format("cannot read the reply: {}", readable.error().message()));
        }
        if (*readable) {
            return {};
        }
        if (on_stop == OnStop::GiveUp && stop_requested()) {
            return failure(ExitCode::ServerFailure, "interrupted before the server replied");
        }
    }
    return failure(ExitCode::ServerFailure, "no reply from the server");
}

}  // namespace

// Sends the request and waits for its reply. An ERR reply is a reply, not a failure: the command
// that sent it knows what it means and turns it into an exit code with exit_code_for().
// The reply FIFO lives only for this one exchange. A new one each time also keeps a later request
// from seeing the end of the stream the server left on the old one, which poll() on Linux reports.
export [[nodiscard]] std::expected<Reply, ClientFailure> send_with_reply(std::string_view ipc,
                                                                  const Request& request,
                                                                  OnStop on_stop = OnStop::GiveUp) {
    if (const auto checked = check_server(ipc); !checked) {
        return std::unexpected{checked.error()};
    }
    // Created and opened before the request is sent, so the server can open it at once.
    // Removed when this function returns, whatever the outcome.
    const std::string path = reply_path(ipc, sender_pid(request));
    // A file at this path was left by a killed client that had the same PID: the PID is ours now.
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    const auto reply_node = FifoNode::create(path);
    if (!reply_node) {
        return failure(ExitCode::InvalidInput,
                       std::format("cannot create the reply FIFO: {}", reply_node.error().message()));
    }
    auto reply_fifo = Fifo::open(reply_node->path(), O_RDONLY | O_NONBLOCK);
    if (!reply_fifo) {
        return failure(ExitCode::InvalidInput,
                       std::format("cannot open the reply FIFO: {}", reply_fifo.error().message()));
    }

    if (const auto sent = write_request(ipc, request); !sent) {
        return std::unexpected{sent.error()};
    }

    if (const auto arrived = wait_for_reply(*reply_fifo, on_stop); !arrived) {
        return std::unexpected{arrived.error()};
    }
    // The server writes a reply in one go, so its rest gets the same deadline as its start.
    const auto frame = reply_fifo->read_frame(kReplyTimeout);
    if (!frame) {
        return failure(ExitCode::ServerFailure,
                       std::format("cannot read the reply: {}", frame.error().message()));
    }
    if (!*frame) {
        return failure(ExitCode::ServerFailure, "the server closed the reply FIFO without a reply");
    }
    auto reply = decode_reply(**frame);
    if (!reply) {
        return failure(ExitCode::ServerFailure, "the reply does not decode");
    }
    return std::move(*reply);
}

// Every reply but the one the command waits for: an ERR carries its own exit code, any other
// type means the server broke the protocol.
export [[nodiscard]] std::unexpected<ClientFailure> refused(const Reply& reply) {
    if (const auto* error = std::get_if<ErrReply>(&reply)) {
        return std::unexpected{ClientFailure{exit_code_for(error->code), error->message}};
    }
    return std::unexpected{ClientFailure{ExitCode::ServerFailure, "unexpected reply from the server"}};
}

// Sends a request that gets no reply: COMMIT and DISCONNECT.
export [[nodiscard]] std::expected<void, ClientFailure> send_without_reply(std::string_view ipc,
                                                             const Request& request) {
    if (const auto checked = check_server(ipc); !checked) {
        return checked;
    }
    return write_request(ipc, request);
}
