// Named pipes that carry whole frames, PROTOCOL.md sections 1, 2 and 4.
module;

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

export module fifo;

import std;
import byte_reader;
import protocol_constants;

namespace {

std::unexpected<std::error_code> last_error() {
    return std::unexpected{std::error_code{errno, std::system_category()}};
}

std::unexpected<std::error_code> bad_message() {
    return std::unexpected{std::make_error_code(std::errc::bad_message)};
}

std::unexpected<std::error_code> timed_out() {
    return std::unexpected{std::make_error_code(std::errc::timed_out)};
}

// Waits until poll() reports one of the events, or the timeout runs out; without a timeout it
// waits as long as it takes. Returns whether an event came.
std::expected<bool, std::error_code> wait_for(
    int fd, short events, std::optional<std::chrono::milliseconds> timeout = std::nullopt) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + timeout.value_or(std::chrono::milliseconds{0});
    pollfd entry{.fd = fd, .events = events, .revents = 0};
    while (true) {
        int timeout_ms = -1;
        if (timeout) {
            // Counted from the deadline, so a poll() repeated after EINTR does not wait longer.
            const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
            timeout_ms = static_cast<int>(std::max(left, std::chrono::milliseconds{0}).count());
        }
        const int ready = ::poll(&entry, 1, timeout_ms);
        if (ready >= 0) {
            return ready > 0;
        }
        if (errno != EINTR) {
            return last_error();
        }
    }
}

}  // namespace

// The FIFO node in the file system. Whoever creates it removes it again: the server owns the main
// and consumer FIFOs, the client owns its reply FIFO. Opening it is a separate step (Fifo), because
// the server creates a consumer FIFO at SUBSCRIBE but opens it only at READY.
export class FifoNode {
public:
    [[nodiscard]]
    static std::expected<FifoNode, std::error_code> create(std::string path) {
        if (::mkfifo(path.c_str(), 0600) == -1) {
            return last_error();
        }
        return FifoNode{std::move(path)};
    }

    FifoNode(FifoNode&& other) noexcept : path_{std::exchange(other.path_, {})} {}

    // Takes only rvalues, as copying is deleted; the old node is removed with `other`.
    FifoNode& operator=(FifoNode other) noexcept {
        std::swap(path_, other.path_);
        return *this;
    }

    ~FifoNode() {
        if (!path_.empty()) {
            ::unlink(path_.c_str());
        }
    }

    const std::string& path() const { return path_; }

private:
    explicit FifoNode(std::string path) : path_{std::move(path)} {}

    std::string path_;
};

// An open end of a FIFO. The flags are the ones PROTOCOL.md requires for each channel, e.g.
// O_RDWR for the server's main FIFO or O_RDONLY | O_NONBLOCK for the client's reply FIFO.
//
// Both reading and writing wait out EAGAIN with poll(), so on a non-blocking end too a call
// transfers a whole frame.
export class Fifo {
public:
    [[nodiscard]]
    static std::expected<Fifo, std::error_code> open(const std::string& path, int flags) {
        while (true) {
            const int fd = ::open(path.c_str(), flags);
            if (fd != -1) {
                return Fifo{fd};
            }
            if (errno != EINTR) {
                return last_error();
            }
        }
    }

    Fifo(Fifo&& other) noexcept : fd_{std::exchange(other.fd_, -1)} {}

    Fifo& operator=(Fifo other) noexcept {
        std::swap(fd_, other.fd_);
        return *this;
    }

    ~Fifo() {
        if (fd_ != -1) {
            ::close(fd_);
        }
    }

    // Writes one whole frame, repeating write() after a partial one: a write larger than PIPE_BUF
    // (512 bytes on macOS) may be split. Fails with std::errc::broken_pipe when no reader is left,
    // provided the process ignores SIGPIPE.
    // With timeout, fails with std::errc::timed_out if the reader has not made room for the whole
    // frame within it (ADR 0006: a consumer that stopped reading). It works only on an end opened
    // O_NONBLOCK: a blocking write() waits in the kernel and never comes back to check. After a
    // timeout part of the frame may already be in the FIFO, so the caller must close it: the
    // reader then sees the stream end inside a frame.
    [[nodiscard]]
    std::expected<void, std::error_code> write_frame(
        std::span<const std::byte> frame,
        std::optional<std::chrono::milliseconds> timeout = std::nullopt) {
        if (frame.size() > kMaxFrameSize) {
            return std::unexpected{std::make_error_code(std::errc::message_size)};
        }
        // One deadline for the whole frame, not one per write(): a reader that takes a byte now
        // and then must not stretch the wait.
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + timeout.value_or(std::chrono::milliseconds{0});
        bool poll_saw_room = false;
        while (!frame.empty()) {
            const ssize_t written = ::write(fd_, frame.data(), frame.size());
            if (written > 0) {
                frame = frame.subspan(static_cast<std::size_t>(written));
                poll_saw_room = false;
            } else if (errno == EAGAIN) {
                // On macOS poll() reports room when only a few bytes are free, and write() still
                // refuses a larger piece. Then poll() does not wait, so the pause keeps the loop
                // from spinning, and the deadline is checked here as poll() never times out.
                if (poll_saw_room) {
                    std::this_thread::sleep_for(kRetryInterval);
                }
                std::optional<std::chrono::milliseconds> left;
                if (timeout) {
                    left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
                    if (*left <= std::chrono::milliseconds{0}) {
                        return timed_out();
                    }
                }
                const auto waited = wait_for(fd_, POLLOUT, left);
                if (!waited) {
                    return std::unexpected{waited.error()};
                }
                if (!*waited) {
                    return timed_out();
                }
                poll_saw_room = true;
            } else if (errno != EINTR) {
                return last_error();
            }
        }
        return {};
    }

    // Reads one whole frame, header included. Returns an empty optional at the end of the stream,
    // when every writer has closed the FIFO between two frames: a consumer that sees it without
    // SHUTDOWN knows the server died. Fails with std::errc::bad_message if len is out of range or
    // the stream ends inside a frame.
    // With rest_timeout, fails with std::errc::timed_out if a frame that has started
    // does not finish within it.
    [[nodiscard]]
    std::expected<std::optional<std::vector<std::byte>>, std::error_code> read_frame(
        std::optional<std::chrono::milliseconds> rest_timeout = std::nullopt) {
        std::optional<std::chrono::steady_clock::time_point> deadline;
        if (rest_timeout) {
            // Waiting for a frame to start has no limit: an idle server just waits.
            if (const auto waited = wait_for(fd_, POLLIN); !waited) {
                return std::unexpected{waited.error()};
            }
            deadline = std::chrono::steady_clock::now() + *rest_timeout;
        }

        std::array<std::byte, kLenFieldSize> len_field{};
        const auto len_read = read_fully(len_field, deadline);
        if (!len_read) {
            return std::unexpected{len_read.error()};
        }
        if (*len_read == 0) {
            return std::nullopt;
        }
        if (*len_read < len_field.size()) {
            return bad_message();
        }

        // Four bytes are always enough for a u32.
        const std::uint32_t len = *ByteReader{len_field}.get_u32();
        if (len < kTypeFieldSize || len > kMaxFrameSize - kLenFieldSize) {
            return bad_message();
        }

        std::vector<std::byte> frame(kLenFieldSize + len);
        std::ranges::copy(len_field, frame.begin());
        const auto rest_read = read_fully(std::span{frame}.subspan(kLenFieldSize), deadline);
        if (!rest_read) {
            return std::unexpected{rest_read.error()};
        }
        if (*rest_read < len) {
            return bad_message();
        }
        return frame;
    }

    // Returns true once a read would not block: data has arrived or every writer has closed.
    // Returns false if the timeout runs out first.
    [[nodiscard]]
    std::expected<bool, std::error_code> wait_readable(std::chrono::milliseconds timeout) {
        return wait_for(fd_, POLLIN, timeout);
    }

    // Reads and throws away every byte that is waiting now, without waiting for more. Returns how
    // many were thrown away. The server uses it after a broken frame (ADR 0004). poll() before
    // each read() keeps it from blocking on the server's blocking main FIFO.
    [[nodiscard]]
    std::expected<std::size_t, std::error_code> discard_waiting() {
        std::array<std::byte, kMaxFrameSize> buffer{};
        std::size_t discarded = 0;
        while (true) {
            const auto readable = wait_for(fd_, POLLIN, std::chrono::milliseconds{0});
            if (!readable) {
                return std::unexpected{readable.error()};
            }
            if (!*readable) {
                return discarded;
            }
            const ssize_t got = ::read(fd_, buffer.data(), buffer.size());
            if (got > 0) {
                discarded += static_cast<std::size_t>(got);
            } else if (got == 0) {
                return discarded; // every writer closed: nothing more can be waiting
            } else if (errno != EINTR && errno != EAGAIN) {
                return last_error();
            }
        }
    }

private:
    // How long write_frame() pauses when poll() and write() disagree about the room.
    static constexpr std::chrono::milliseconds kRetryInterval{1};

    explicit Fifo(int fd) : fd_{fd} {}

    // Fills the buffer, waiting for more data as needed. Returns how many bytes were read:
    // fewer than the buffer holds only if the stream ended.
    // With a deadline, fails with std::errc::timed_out if the buffer is not full by then.
    std::expected<std::size_t, std::error_code> read_fully(
        std::span<std::byte> buffer,
        std::optional<std::chrono::steady_clock::time_point> deadline) {
        std::size_t filled = 0;
        while (filled < buffer.size()) {
            if (deadline) {
                const auto left = std::chrono::ceil<std::chrono::milliseconds>(
                    *deadline - std::chrono::steady_clock::now());
                const auto readable = wait_for(fd_, POLLIN, left);
                if (!readable) {
                    return std::unexpected{readable.error()};
                }
                if (!*readable) {
                    return timed_out();
                }
            }

            const ssize_t got = ::read(fd_, buffer.data() + filled, buffer.size() - filled);
            if (got > 0) {
                filled += static_cast<std::size_t>(got);
            } else if (got == 0) {
                break;
            } else if (errno == EAGAIN) {
                if (deadline) {
                    continue;
                }
                if (const auto waited = wait_for(fd_, POLLIN); !waited) {
                    return std::unexpected{waited.error()};
                }
            } else if (errno != EINTR) {
                return last_error();
            }
        }
        return filled;
    }

    int fd_;
};