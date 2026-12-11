// Client process exit codes and the ErrorType -> exit code mapping, PROTOCOL.md sections 3 and 4.
export module exit_codes;

import protocol_types;

export enum class ExitCode : int {
    Success = 0,
    InvalidInput = 1,
    NotFoundOrBusy = 2,
    // Also used without an ERR reply: reply timeout, consumer FIFO EOF without SHUTDOWN.
    ServerFailure = 3,
};

// No `default`: -Wswitch flags a new ErrorType that is missing here.
// TooLarge -> 1 or 2 is an open question in PROTOCOL.md section 6; update it once decided.
export constexpr ExitCode exit_code_for(ErrorType error) {
    switch (error) {
    case ErrorType::TopicExists:
    case ErrorType::TopicNotFound:
    case ErrorType::ClientNotFound:
    case ErrorType::ClientBusy:
        return ExitCode::NotFoundOrBusy;
    case ErrorType::TooLarge:
        return ExitCode::InvalidInput;
    case ErrorType::ShuttingDown:
    case ErrorType::BadRequest:
        return ExitCode::ServerFailure;
    }
    // Only reached for a value outside the enumerators, e.g. a corrupt code from the wire.
    return ExitCode::ServerFailure;
}
