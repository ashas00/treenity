export module protocol_constants;

import std;

// Frame layout, PROTOCOL.md section 2: [u32 len][u8 type][payload]
export inline constexpr std::size_t kMaxFrameSize = 4096;
export inline constexpr std::size_t kLenFieldSize = sizeof(std::uint32_t);
export inline constexpr std::size_t kTypeFieldSize = sizeof(std::uint8_t);
export inline constexpr std::size_t kFrameHeaderSize = kLenFieldSize + kTypeFieldSize;
export inline constexpr std::size_t kClientPidSize = sizeof(std::uint32_t);
export inline constexpr std::size_t kStrLenFieldSize = sizeof(std::uint16_t);

// Limits, PROTOCOL.md sections 1 and 3
export inline constexpr std::size_t kMaxRecordSize = 1024;
export inline constexpr std::size_t kMaxNameLength = 32;

// Timeouts, PROTOCOL.md section 4
export inline constexpr std::chrono::seconds kReplyTimeout{2};
export inline constexpr std::chrono::seconds kShutdownGrace{5};

// How long the rest of a frame may take once it has started to arrive,
// PROTOCOL.md section 2 and ADR 0004
export inline constexpr std::chrono::milliseconds kFrameRestTimeout{100};

// How long the server waits for a consumer to make room for one delivery before it drops the
// consumer, ADR 0006
export inline constexpr std::chrono::seconds kDeliverTimeout{1};

// Channel paths, PROTOCOL.md section 1
export inline constexpr std::string_view kReplySuffix = "@reply.";
export inline constexpr std::string_view kConsumerSeparator = ".";
export inline constexpr std::string_view kLockSuffix = "@lock";

// The largest request, PRODUCE with a topic of maximum length and a record of maximum size,
// must fit in one frame.
static_assert(kFrameHeaderSize + kClientPidSize
                  + (kStrLenFieldSize + kMaxNameLength)   // str topic
                  + 2 * kStrLenFieldSize + kMaxRecordSize // bytes key + bytes value
              <= kMaxFrameSize);

// A str length prefix is a u16, so the limits must fit in it.
static_assert(kMaxNameLength <= std::numeric_limits<std::uint16_t>::max());
static_assert(kMaxRecordSize <= std::numeric_limits<std::uint16_t>::max());
