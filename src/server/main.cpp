// The server process (subject VIII.1): prints its IPC path on stdout, then answers requests until
// SIGINT or SIGTERM (VI.8).
#include <unistd.h>

import std;
import ipc_paths;
import server;
import stop_signal;

int main() {
    // Before the files exist, so no signal can kill the server and leave them behind.
    if (const auto installed = install_stop_handlers(); !installed) {
        std::println(std::cerr, "server: cannot handle SIGINT/SIGTERM: {}", installed.error().message());
        return 1;
    }
    auto server = Server::start(default_server_ipc(static_cast<std::uint32_t>(::getpid())));
    if (!server) {
        std::println(std::cerr, "server: cannot create the IPC files: {}", server.error().message());
        return 1;
    }
    // The only line on stdout. Flushed at once: a test reading it through a pipe would otherwise
    // wait for the buffer to fill.
    std::cout << server->ipc() << std::endl;

    while (!stop_requested()) {
        const auto request_waiting = server->wait_for_request(kStopCheckInterval);
        if (!request_waiting) {
            std::println(std::cerr, "server: the main FIFO failed: {}", request_waiting.error().message());
            return 1;
        }
        if (!*request_waiting) {
            continue;
        }
        if (const auto served = server->serve_one(); !served) {
            std::println(std::cerr, "server: the main FIFO failed: {}", served.error().message());
            return 1;
        }
    }
    // Returning from main destroys the server, which removes the main FIFO and the lock file.
    return 0;
}
