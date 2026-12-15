// The server process (subject VIII.1): prints its IPC path on stdout, then answers requests.
#include <unistd.h>

import std;
import ipc_paths;
import server;

int main() {
    auto server = Server::start(default_server_ipc(static_cast<std::uint32_t>(::getpid())));
    if (!server) {
        std::println(std::cerr, "server: cannot create the IPC files: {}", server.error().message());
        return 1;
    }
    // The only line on stdout. Flushed at once: a test reading it through a pipe would otherwise
    // wait for the buffer to fill.
    std::cout << server->ipc() << std::endl;

    // Until #48, SIGINT and SIGTERM kill the server with its files still in /tmp.
    std::println(std::cerr, "server: TODO remove the IPC files on SIGINT/SIGTERM (#48)");

    while (true) {
        if (const auto served = server->serve_one(); !served) {
            std::println(std::cerr, "server: the main FIFO failed: {}", served.error().message());
            return 1;
        }
    }
}
