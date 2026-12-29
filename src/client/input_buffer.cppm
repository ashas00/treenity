// Reads stdin so that SIGINT and SIGTERM end the input. std::cin cannot do that: it stays blocked
// in read() until more data comes, and a producer may wait for its next line forever.
module;

#include <errno.h>
#include <poll.h>
#include <unistd.h>

export module input_buffer;

import std;
import stop_signal;

// The source behind a std::istream: the stream calls underflow() when it has used up the buffer.
// After a signal the stream ends as at EOF, maybe inside a record, so the caller must check
// stop_requested() before it uses what it has read.
export class InputBuffer : public std::streambuf {
public:
    explicit InputBuffer(int fd) : fd_{fd} {}

protected:
    // Throws if the input cannot be read: the stream catches it and sets its badbit, which is the
    // only way to tell the stream that this is not the end of the input.
    int_type underflow() override {
        while (!stop_requested()) {
            pollfd entry{.fd = fd_, .events = POLLIN, .revents = 0};
            const int ready = ::poll(&entry, 1, static_cast<int>(kStopCheckInterval.count()));
            if (ready == -1 && errno != EINTR) {
                throw std::system_error{errno, std::system_category(), "poll"};
            }
            if (ready <= 0) {
                continue;
            }
            const ssize_t got = ::read(fd_, buffer_.data(), buffer_.size());
            if (got > 0) {
                setg(buffer_.data(), buffer_.data(), buffer_.data() + got);
                return traits_type::to_int_type(buffer_.front());
            }
            if (got == 0) {
                break;
            }
            if (errno != EINTR && errno != EAGAIN) {
                throw std::system_error{errno, std::system_category(), "read"};
            }
        }
        return traits_type::eof();
    }

private:
    int fd_;
    std::array<char, 4096> buffer_{};
};
