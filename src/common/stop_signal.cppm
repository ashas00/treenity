// Stopping on SIGINT and SIGTERM (subject VI.8, VI.12). The handler only sets a flag: the
// program's loop waits at most kStopCheckInterval at a time and checks the flag in between, so
// the real work (closing, removing files) runs outside the handler, where any function may be
// called. The server uses it now, the consumer will too (M4).
module;

#include <errno.h>
#include <signal.h>

export module stop_signal;

import std;

namespace {

// A lock-free atomic is the one kind of variable a signal handler may write that the rest of the
// program, other threads included, reads reliably.
std::atomic<bool> stop_flag{false};
static_assert(std::atomic<bool>::is_always_lock_free);

void on_stop_signal(int) { stop_flag.store(true); }

}  // namespace

// The longest the program waits before it looks at the flag again: the delay between a signal and
// the start of the shutdown. The subject allows 5 s for the whole shutdown.
export inline constexpr std::chrono::milliseconds kStopCheckInterval{100};

// From now on SIGINT and SIGTERM set the flag instead of killing the process.
export [[nodiscard]] std::expected<void, std::error_code> install_stop_handlers() {
    struct sigaction action{};
    action.sa_handler = on_stop_signal;
    sigemptyset(&action.sa_mask);
    for (const int signal : {SIGINT, SIGTERM}) {
        if (::sigaction(signal, &action, nullptr) == -1) {
            return std::unexpected{std::error_code{errno, std::system_category()}};
        }
    }
    return {};
}

export [[nodiscard]] bool stop_requested() { return stop_flag.load(); }
