module;

#include <limits.h>

export module protocol_constants;

import std;

export inline constexpr std::size_t kMaxFrameSize = 4096;
export inline constexpr std::size_t kLenFieldSize = 4;
export inline constexpr std::size_t kTypeFieldSize = 1;
export inline constexpr std::size_t kFrameHeaderSize = 5;
export inline constexpr std::size_t kClientPidSize = 4;
export inline constexpr std::size_t kStrLenFieldSize = 2;
export inline constexpr std::size_t kMaxRecordSize = 1024;
export inline constexpr std::size_t kMaxNameLength = 32;
export inline constexpr std::chrono::seconds kReplyTimeout{2};
export inline constexpr std::chrono::seconds kShutdownGrace{5};
export inline constexpr std::string_view kReplySuffix = "@reply.";
export inline constexpr std::string_view kConsumerSeparator = ".";

static_assert(kMaxFrameSize == PIPE_BUF);
