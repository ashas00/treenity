// FIFO and lock file paths, PROTOCOL.md section 1. Every path is built from <ipc>,
// the path the server prints on start.
export module ipc_paths;

import std;
import name_validation;
import protocol_constants;

export std::string default_server_ipc(std::uint32_t server_pid) {
    return std::format("/tmp/treenity.server.{}", server_pid);
}

export std::string main_path(std::string_view ipc) {
    return std::string{ipc};
}

export std::string reply_path(std::string_view ipc, std::uint32_t client_pid) {
    return std::format("{}{}{}", ipc, kReplySuffix, client_pid);
}

// A name outside the rule could contain '/' or '@' and point at another file.
export std::optional<std::string> consumer_path(std::string_view ipc, std::string_view subscriber) {
    if (!is_valid_name(subscriber)) {
        return std::nullopt;
    }
    return std::format("{}{}{}", ipc, kConsumerSeparator, subscriber);
}

export std::string lock_path(std::string_view ipc) {
    return std::format("{}{}", ipc, kLockSuffix);
}
