// The client process (subject VIII.1): checks its arguments, runs one command against the server
// and exits with the code PROTOCOL.md section 4 gives. Only the command's own output goes to stdout.
#include <signal.h>
#include <unistd.h>

import std;
import arguments;
import client_request;
import commands;
import exit_codes;
import input_buffer;
import producer;
import stop_signal;

namespace {

// EX_SOFTWARE from sysexits.h. Outside the subject's exit codes 0-3, so no e2e scenario can pass
// against a stub by accident, and a script can tell "not built yet" from a real error.
constexpr int kNotImplemented = 70;

int fail(const ClientFailure& failure) {
    std::println(std::cerr, "client: {}", failure.message);
    return static_cast<int>(failure.exit_code);
}

int finish(const std::expected<std::string, ClientFailure>& output) {
    if (!output) {
        return fail(output.error());
    }
    std::println("{}", *output);
    return static_cast<int>(ExitCode::Success);
}

// A PR that implements a command removes its call here and its line in
// tests/e2e/scenarios/unimplemented_commands.sh.
int not_implemented(std::string_view command, std::string_view implemented_by) {
    std::println(std::cerr, "client: TODO {}: not implemented yet ({})", command, implemented_by);
    return kNotImplemented;
}

}  // namespace

int main(int argc, char* argv[]) {
    const std::vector<std::string_view> args(argv + std::min(argc, 1), argv + argc);
    const auto arguments = parse_arguments(args);
    if (!arguments) {
        std::println(std::cerr, "client: {}\n{}", arguments.error(), kUsage);
        return static_cast<int>(ExitCode::InvalidInput);
    }
    // A server that dies while the request is written shows up as EPIPE, so the client can exit 3
    // instead of being killed by SIGPIPE.
    ::signal(SIGPIPE, SIG_IGN);
    // Killed by a signal, the client would leave its reply FIFO behind.
    if (const auto installed = install_stop_handlers(); !installed) {
        std::println(std::cerr, "client: cannot handle SIGINT/SIGTERM: {}", installed.error().message());
        return static_cast<int>(ExitCode::InvalidInput);
    }

    const auto client_pid = static_cast<std::uint32_t>(::getpid());
    const Command& command = arguments->command;
    if (const auto* create = std::get_if<CreateCommand>(&command)) {
        return finish(run_create(arguments->ipc, client_pid, *create));
    }
    if (std::holds_alternative<ListCommand>(command)) {
        return finish(run_list(arguments->ipc, client_pid));
    }
    if (const auto* produce = std::get_if<ProduceCommand>(&command)) {
        InputBuffer stdin_buffer{STDIN_FILENO};
        std::istream input{&stdin_buffer};
        const auto produced = run_produce(arguments->ipc, client_pid, *produce, input);
        return produced ? static_cast<int>(ExitCode::Success) : fail(produced.error());
    }
    if (std::holds_alternative<SubscribeCommand>(command)) {
        return not_implemented("subscribe", "M4: #51, #72");
    }
    return not_implemented("info", "M4: #73");
}
