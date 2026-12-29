// The error of the system call that has just failed, for functions that return std::expected.
module;

#include <errno.h>

export module last_error;

import std;

// Call it right after the failure: the next system call may change errno.
export [[nodiscard]] std::unexpected<std::error_code> last_error() {
    return std::unexpected{std::error_code{errno, std::system_category()}};
}
