// Placeholder client (#79): says on stderr which command is not implemented yet and which issues
// will implement it, so running ./client shows what is left. #49 replaces it with the real parser.
import std;

namespace {

// EX_SOFTWARE from sysexits.h. Outside the subject's exit codes 0-3, so no e2e scenario can pass
// against a stub by accident, and a script can tell "not built yet" from a real error.
constexpr int not_implemented = 70;

struct Command {
    std::string_view name;
    std::string_view implemented_by; // milestone and issues
};

// A PR that implements a command removes its row here and its line in
// tests/e2e/scenarios/unimplemented_commands.sh.
constexpr std::array commands{
    Command{.name = "create", .implemented_by = "M1: #44, #47, #49"},
    Command{.name = "list", .implemented_by = "M1: #44, #47, #49"},
    Command{.name = "produce", .implemented_by = "M3: #50, #71"},
    Command{.name = "subscribe", .implemented_by = "M4: #51, #72"},
    Command{.name = "info", .implemented_by = "M4: #73"},
};

void print_usage() {
    std::println(std::cerr, "usage: ./client <ipc_identifier> <command> [arguments]");
    std::println(std::cerr, "commands not implemented yet:");
    for (const Command& command : commands) {
        std::println(std::cerr, "  {:<10} TODO ({})", command.name, command.implemented_by);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    const std::span args(argv, static_cast<std::size_t>(argc));
    // Only the command name is looked at: checking the arguments is #49's parser, not the stub's.
    if (args.size() >= 3) {
        const std::string_view name = args[2];
        const auto* command = std::ranges::find(commands, name, &Command::name);
        if (command != commands.end()) {
            std::println(std::cerr, "client: TODO {}: not implemented yet ({})", command->name,
                         command->implemented_by);
            return not_implemented;
        }
        std::println(std::cerr, "client: unknown command '{}'", name);
    }
    print_usage();
    return not_implemented;
}
