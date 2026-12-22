// The lock file <ipc>@lock, PROTOCOL.md sections 1, 2 and 4. A request frame can be larger than
// PIPE_BUF (512 bytes on macOS), so clients write to the main FIFO one at a time under this lock.
module;

#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

export module request_lock;

import std;

namespace {

std::unexpected<std::error_code> last_error() {
    return std::unexpected{std::error_code{errno, std::system_category()}};
}

}  // namespace

// The lock file itself. The server creates it next to the main FIFO and it is removed together
// with its owner, like the FIFOs.
export class LockFile {
public:
    [[nodiscard]]
    static std::expected<LockFile, std::error_code> create(std::string path) {
        const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd == -1) {
            return last_error();
        }
        // Only clients lock the file, so the server needs no descriptor of it.
        ::close(fd);
        return LockFile{std::move(path)};
    }

    LockFile(LockFile&& other) noexcept : path_{std::exchange(other.path_, {})} {}

    // Takes only rvalues, as copying is deleted; the old file is removed with `other`.
    LockFile& operator=(LockFile other) noexcept {
        std::swap(path_, other.path_);
        return *this;
    }

    ~LockFile() {
        if (!path_.empty()) {
            ::unlink(path_.c_str());
        }
    }

    const std::string& path() const { return path_; }

private:
    explicit LockFile(std::string path) : path_{std::move(path)} {}

    std::string path_;
};

// An exclusive lock on the lock file, held by a client while it writes one request.
// Released when the object is destroyed, before the client waits for the reply.
export class RequestLock {
public:
    // Waits until no other client holds the lock. Fails with ENOENT when there is no lock file,
    // that is, no server is running, and with std::errc::timed_out when the lock is still taken
    // after timeout: its holder may be stuck on the full main FIFO of a server that hangs.
    // A blocking flock() has no timeout, so this tries again and again instead.
    [[nodiscard]]
    static std::expected<RequestLock, std::error_code> acquire(const std::string& path,
                                                               std::chrono::milliseconds timeout) {
        constexpr std::chrono::milliseconds kRetryInterval{1};
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (true) {
            auto lock = try_acquire(path);
            if (!lock) {
                return std::unexpected{lock.error()};
            }
            if (*lock) {
                return std::move(**lock);
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::unexpected{std::make_error_code(std::errc::timed_out)};
            }
            std::this_thread::sleep_for(kRetryInterval);
        }
    }

    // Takes the lock only if nobody holds it, without waiting: an empty optional means a client
    // holds it. The server uses it after a broken frame (ADR 0004): while it holds the lock, no
    // client is halfway through writing a frame. It must not wait, as a client blocked on a full
    // main FIFO keeps the lock until the server reads.
    [[nodiscard]]
    static std::expected<std::optional<RequestLock>, std::error_code> try_acquire(const std::string& path) {
        const int fd = ::open(path.c_str(), O_RDWR);
        if (fd == -1) {
            return last_error();
        }
        while (::flock(fd, LOCK_EX | LOCK_NB) == -1) {
            if (errno != EINTR) {
                const auto error = last_error();
                ::close(fd);
                if (error.error() == std::errc::operation_would_block) {
                    return std::nullopt;
                }
                return error;
            }
        }
        return RequestLock{fd};
    }

    RequestLock(RequestLock&& other) noexcept : fd_{std::exchange(other.fd_, -1)} {}

    RequestLock& operator=(RequestLock other) noexcept {
        std::swap(fd_, other.fd_);
        return *this;
    }

    // Closing the descriptor releases the flock.
    ~RequestLock() {
        if (fd_ != -1) {
            ::close(fd_);
        }
    }

private:
    explicit RequestLock(int fd) : fd_{fd} {}

    int fd_;
};
