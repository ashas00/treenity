// The server's IPC files and its request loop, PROTOCOL.md sections 1, 2 and 4.
module;

#include <fcntl.h>
#include <signal.h>

export module server;

import std;
import byte_reader;
import fifo;
import ipc_paths;
import message_codec;
import protocol_constants;
import protocol_types;
import reply_messages;
import request_handlers;
import request_messages;
import request_lock;
import topic_log;

namespace {

void log_error(std::string_view what, const std::error_code& error) {
    std::println(std::cerr, "server: {}: {}", what, error.message());
}

// Every request starts its payload with the sender's PID (PROTOCOL.md section 2), so a frame that
// does not decode can still be answered if it is long enough to hold one.
std::optional<std::uint32_t> sender_pid(std::span<const std::byte> frame) {
    if (frame.size() < kFrameHeaderSize) {
        return std::nullopt;
    }
    return ByteReader{frame.subspan(kFrameHeaderSize)}.get_u32();
}

std::uint32_t sender_pid(const Request& request) {
    return std::visit([](const auto& message) { return message.client_pid; }, request);
}

}  // namespace

// Owns the main FIFO, the lock file and the topics. The files are removed when the Server is
// destroyed (FifoNode, LockFile).
export class Server {
public:
    // Creates the main FIFO and the lock file at ipc and opens the main FIFO.
    [[nodiscard]]
    static std::expected<Server, std::error_code> start(std::string ipc) {
        // A write to a client that has just closed its reply FIFO must fail with EPIPE, not kill
        // the server with SIGPIPE.
        ::signal(SIGPIPE, SIG_IGN);

        // Files left at the same path by a server that crashed with the same PID are replaced:
        // no running server can own them, since the PID is ours now.
        std::error_code ignored;
        std::filesystem::remove(main_path(ipc), ignored);
        std::filesystem::remove(lock_path(ipc), ignored);

        auto node = FifoNode::create(main_path(ipc));
        if (!node) {
            return std::unexpected{node.error()};
        }
        auto lock_file = LockFile::create(lock_path(ipc));
        if (!lock_file) {
            return std::unexpected{lock_file.error()};
        }
        // O_RDWR: the server holds a write end itself, so it never sees EOF when the last client
        // closes the FIFO, and opening does not wait for a first client (PROTOCOL.md section 1).
        auto main_fifo = Fifo::open(node->path(), O_RDWR);
        if (!main_fifo) {
            return std::unexpected{main_fifo.error()};
        }
        return Server{std::move(ipc), std::move(*node), std::move(*lock_file), std::move(*main_fifo)};
    }

    [[nodiscard]] const std::string& ipc() const { return ipc_; }

    // Returns true once a request has started to arrive, false after timeout without one. Lets
    // the loop check for a stop signal between waits instead of blocking in read().
    [[nodiscard]]
    std::expected<bool, std::error_code> wait_for_request(std::chrono::milliseconds timeout) {
        return main_fifo_.wait_readable(timeout);
    }

    // Waits for one request and answers it. A bad frame or a client that is gone is logged and
    // ends only this request; an error is returned only when the main FIFO itself fails.
    [[nodiscard]]
    std::expected<void, std::error_code> serve_one() {
        const auto frame = main_fifo_.read_frame(kFrameRestTimeout);
        if (!frame) {
            // A broken frame (ADR 0004): no reply, as its client_pid cannot be trusted.
            if (frame.error() == std::errc::timed_out || frame.error() == std::errc::bad_message) {
                log_error("broken frame on the main FIFO", frame.error());
                return drain_after_broken_frame();
            }
            return std::unexpected{frame.error()};
        }
        if (!*frame) {
            // Cannot happen while the server holds its own write end (O_RDWR).
            return std::unexpected{std::make_error_code(std::errc::broken_pipe)};
        }

        const auto request = decode_request(**frame);
        if (!request) {
            std::println(std::cerr, "server: a request that does not decode");
            if (const auto pid = sender_pid(**frame)) {
                send_reply(*pid, ErrReply{ErrorType::BadRequest, "the request does not decode"});
            }
            return {};
        }

        const Reply reply = handle_request(*request, topics_);
        if (expects_reply(*request)) {
            send_reply(sender_pid(*request), reply);
        }
        return {};
    }

private:
    // After a broken frame the server no longer knows where the next frame starts (ADR 0004).
    // It throws away what is waiting until it holds the request lock: then no client is halfway
    // through a frame, so once that last part is thrown away too, the stream starts at a frame
    // boundary. The requests thrown away get no reply; their clients time out and exit 3.
    //
    // It never waits for the lock: a client blocked on a full main FIFO keeps the lock until the
    // server reads, so it keeps reading while it tries. It gives up after kReplyTimeout, by when
    // every client waiting for a reply has given up too, so that a client stuck while holding the
    // lock does not keep the server from its stop check. If the stream is still out of step, the
    // next read fails again and the drain starts over.
    [[nodiscard]]
    std::expected<void, std::error_code> drain_after_broken_frame() {
        constexpr std::chrono::milliseconds kRetryInterval{10};
        const auto give_up_at = std::chrono::steady_clock::now() + kReplyTimeout;
        std::size_t discarded = 0;
        while (std::chrono::steady_clock::now() < give_up_at) {
            const auto dropped = main_fifo_.discard_waiting();
            if (!dropped) {
                return std::unexpected{dropped.error()};
            }
            discarded += *dropped;

            const auto lock = RequestLock::try_acquire(lock_file_.path());
            if (!lock) {
                // Not the main FIFO failing, so the server keeps serving, as after any bad request.
                log_error("cannot try the request lock", lock.error());
                return {};
            }
            if (*lock) {
                // Bytes written before we got the lock; the lock is released on return.
                const auto last = main_fifo_.discard_waiting();
                if (!last) {
                    return std::unexpected{last.error()};
                }
                std::println(std::cerr, "server: dropped {} bytes after the broken frame",
                             discarded + *last);
                return {};
            }
            // A client holds the lock: wait for its bytes, or a moment, then try again.
            if (const auto readable = main_fifo_.wait_readable(kRetryInterval); !readable) {
                return std::unexpected{readable.error()};
            }
        }
        std::println(std::cerr, "server: the request lock stayed busy, dropped {} bytes", discarded);
        return {};
    }

    Server(std::string ipc, FifoNode main_node, LockFile lock_file, Fifo main_fifo)
        : ipc_{std::move(ipc)},
          main_node_{std::move(main_node)},
          lock_file_{std::move(lock_file)},
          main_fifo_{std::move(main_fifo)} {}

    // One frame on <ipc>@reply.<pid>. The client opened it for reading before it sent the
    // request; if it is gone (ENOENT) or no longer reads (ENXIO), the client died and the reply
    // is dropped.
    void send_reply(std::uint32_t client_pid, const Reply& reply) {
        const auto frame = encode(reply);
        if (!frame) {
            std::println(std::cerr, "server: a reply to {} does not fit in a frame", client_pid);
            return;
        }
        auto reply_fifo = Fifo::open(reply_path(ipc_, client_pid), O_WRONLY | O_NONBLOCK);
        if (!reply_fifo) {
            log_error(std::format("cannot open the reply FIFO of {}", client_pid), reply_fifo.error());
            return;
        }
        if (const auto written = reply_fifo->write_frame(*frame); !written) {
            log_error(std::format("cannot reply to {}", client_pid), written.error());
        }
    }

    std::string ipc_;
    // Declared in the order they are made, so they are destroyed the other way round: the FIFO
    // is closed before its node is removed.
    FifoNode main_node_;
    LockFile lock_file_;
    Fifo main_fifo_;
    TopicRegistry topics_;
};
