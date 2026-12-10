// Name rule for topics and subscribers, PROTOCOL.md section 1: ^[a-zA-Z0-9_.-]{1,32}$
// Names become parts of FIFO paths (<ipc>.<name>). Without '@' and '/' a name can neither
// collide with a reply FIFO nor leave the directory.
export module name_validation;

import std;
import protocol_constants;

// Explicit ASCII ranges instead of std::isalnum: that one depends on the locale
// and is not constexpr. Bytes of non-ASCII characters fall outside every range.
constexpr bool is_name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'
           || c == '.' || c == '-';
}

export constexpr bool is_valid_name(std::string_view name) {
    return !name.empty() && name.size() <= kMaxNameLength && std::ranges::all_of(name, is_name_char);
}
