// The client's command line (subject VIII.1). Everything that can be wrong with the arguments is
// found here, before the server is contacted: exit 1 comes before any other failure (PROTOCOL.md
// section 4, "Client exit codes").
export module arguments;

import std;
import name_validation;

export struct CreateCommand {
    std::string topic;

    bool operator==(const CreateCommand&) const = default;
};

export struct ListCommand {
    bool operator==(const ListCommand&) const = default;
};

export struct InfoCommand {
    std::string subscriber;

    bool operator==(const InfoCommand&) const = default;
};

export struct ProduceCommand {
    std::string topic;
    bool raw = false;

    bool operator==(const ProduceCommand&) const = default;
};

export struct SubscribeCommand {
    std::string topic;
    std::string subscriber;
    std::string prefix{};                   // empty = all messages
    std::optional<std::uint32_t> offset{};  // no value = --offset was not given
    bool raw = false;

    bool operator==(const SubscribeCommand&) const = default;
};

export using Command =
    std::variant<CreateCommand, ListCommand, InfoCommand, ProduceCommand, SubscribeCommand>;

export struct Arguments {
    std::string ipc;
    Command command;

    bool operator==(const Arguments&) const = default;
};

export inline constexpr std::string_view kUsage =
    "usage: ./client <ipc_identifier> create <topic>\n"
    "       ./client <ipc_identifier> list\n"
    "       ./client <ipc_identifier> info <subscriber>\n"
    "       ./client <ipc_identifier> produce <topic> [--raw]\n"
    "       ./client <ipc_identifier> subscribe <topic> <subscriber> [--prefix <prefix>]"
    " [--offset <offset>] [--raw]";

namespace {

using Args = std::span<const std::string_view>;
using ParsedCommand = std::expected<Command, std::string>;

std::unexpected<std::string> invalid_name(std::string_view kind, std::string_view name) {
    return std::unexpected{
        std::format("invalid {} name '{}': 1 to 32 characters from a-z A-Z 0-9 _ . -", kind, name)};
}

// The whole text must be a number that fits: from_chars alone would accept the 12 of "12abc".
std::optional<std::uint32_t> parse_offset(std::string_view text) {
    std::uint32_t offset{};
    const char* const end = text.data() + text.size();
    const auto [parsed_to, error] = std::from_chars(text.data(), end, offset);
    if (error != std::errc{} || parsed_to != end) {
        return std::nullopt;
    }
    return offset;
}

ParsedCommand parse_create(Args args) {
    if (args.size() != 1) {
        return std::unexpected{"create takes one argument: <topic>"};
    }
    if (!is_valid_name(args[0])) {
        return invalid_name("topic", args[0]);
    }
    return CreateCommand{std::string{args[0]}};
}

ParsedCommand parse_list(Args args) {
    if (!args.empty()) {
        return std::unexpected{"list takes no arguments"};
    }
    return ListCommand{};
}

ParsedCommand parse_info(Args args) {
    if (args.size() != 1) {
        return std::unexpected{"info takes one argument: <subscriber>"};
    }
    if (!is_valid_name(args[0])) {
        return invalid_name("subscriber", args[0]);
    }
    return InfoCommand{std::string{args[0]}};
}

ParsedCommand parse_produce(Args args) {
    const bool raw = args.size() == 2 && args[1] == "--raw";
    if (args.size() != 1 && !raw) {
        return std::unexpected{"produce takes <topic> [--raw]"};
    }
    if (!is_valid_name(args[0])) {
        return invalid_name("topic", args[0]);
    }
    return ProduceCommand{std::string{args[0]}, raw};
}

// The names are found by their place, not by how they look: "--raw" is a valid name too.
ParsedCommand parse_subscribe(Args args) {
    if (args.size() < 2) {
        return std::unexpected{"subscribe needs <topic> <subscriber>"};
    }
    if (!is_valid_name(args[0])) {
        return invalid_name("topic", args[0]);
    }
    if (!is_valid_name(args[1])) {
        return invalid_name("subscriber", args[1]);
    }
    SubscribeCommand command{.topic = std::string{args[0]}, .subscriber = std::string{args[1]}};

    std::set<std::string_view> seen;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const std::string_view option = args[i];
        if (option != "--raw" && option != "--prefix" && option != "--offset") {
            return std::unexpected{std::format("unknown argument '{}'", option)};
        }
        if (!seen.insert(option).second) {
            return std::unexpected{std::format("{} is given twice", option)};
        }
        if (option == "--raw") {
            command.raw = true;
            continue;
        }
        ++i;
        if (i == args.size()) {
            return std::unexpected{std::format("{} needs a value", option)};
        }
        if (option == "--prefix") {
            command.prefix = args[i];
            continue;
        }
        command.offset = parse_offset(args[i]);
        if (!command.offset) {
            return std::unexpected{
                std::format("invalid offset '{}': a whole number from 0 to {}", args[i],
                            std::numeric_limits<std::uint32_t>::max())};
        }
    }
    return command;
}

ParsedCommand parse_command(std::string_view name, Args args) {
    if (name == "create") {
        return parse_create(args);
    }
    if (name == "list") {
        return parse_list(args);
    }
    if (name == "info") {
        return parse_info(args);
    }
    if (name == "produce") {
        return parse_produce(args);
    }
    if (name == "subscribe") {
        return parse_subscribe(args);
    }
    return std::unexpected{std::format("unknown command '{}'", name)};
}

}  // namespace

// `args` are the arguments without the program name. The error is the reason, for stderr.
export [[nodiscard]] std::expected<Arguments, std::string> parse_arguments(
    std::span<const std::string_view> args) {
    if (args.size() < 2) {
        return std::unexpected{"an IPC identifier and a command are needed"};
    }
    auto command = parse_command(args[1], args.subspan(2));
    if (!command) {
        return std::unexpected{std::move(command.error())};
    }
    return Arguments{std::string{args[0]}, std::move(*command)};
}
