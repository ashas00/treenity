// Placeholder server (#79): lists on stderr the startup steps that are not implemented yet, then
// exits. It never prints an IPC path, not even a fake one: every e2e scenario that starts a server
// must keep failing until the real server (#47) prints one.
import std;

namespace {

// EX_SOFTWARE from sysexits.h, the same code as the client stub: outside the subject's 0-3.
constexpr int not_implemented = 70;

// A PR that implements a step removes its line here.
constexpr std::array<std::string_view, 2> missing_steps{
    "create the main FIFO and print the IPC path (#47)",
    "remove the IPC files on SIGINT/SIGTERM (#48)",
};

} // namespace

int main() {
    for (const std::string_view step : missing_steps) {
        std::println(std::cerr, "server: TODO {}", step);
    }
    return not_implemented;
}
