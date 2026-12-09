#include "types.cpp"

#include <cstdint>
#include <type_traits>
#include <utility>

using MessageValue = std::underlying_type_t<MESSAGE_TYPE>;

struct MessageTypes
{
	MESSAGE_TYPE create;
	MESSAGE_TYPE list;
	MESSAGE_TYPE info;
	MESSAGE_TYPE produce_open;
	MESSAGE_TYPE produce;
	MESSAGE_TYPE subscribe;
	MESSAGE_TYPE ready;
	MESSAGE_TYPE commit;
	MESSAGE_TYPE disconnect;
	MESSAGE_TYPE ok;
	MESSAGE_TYPE err;
	MESSAGE_TYPE topics;
	MESSAGE_TYPE client_info;
	MESSAGE_TYPE deliver;
	MESSAGE_TYPE shutdown;
};

constexpr bool has_value(MESSAGE_TYPE type, std::uint8_t expected)
{
	return static_cast<MessageValue>(type) == static_cast<MessageValue>(expected);
}

constexpr MessageTypes message_types{
	MESSAGE_TYPE::CREATE,
	MESSAGE_TYPE::LIST,
	MESSAGE_TYPE::INFO,
	MESSAGE_TYPE::PRODUCE_OPEN,
	MESSAGE_TYPE::PRODUCE,
	MESSAGE_TYPE::SUBSCRIBE,
	MESSAGE_TYPE::READY,
	MESSAGE_TYPE::COMMIT,
	MESSAGE_TYPE::DISCONNECT,
	MESSAGE_TYPE::OK,
	MESSAGE_TYPE::ERR,
	MESSAGE_TYPE::TOPICS,
	MESSAGE_TYPE::CLIENT_INFO,
	MESSAGE_TYPE::DELIVER,
	MESSAGE_TYPE::SHUTDOWN
};

static_assert(sizeof(MESSAGE_TYPE) == sizeof(std::uint8_t));
static_assert(has_value(message_types.create, 0x01));
static_assert(has_value(message_types.list, 0x02));
static_assert(has_value(message_types.info, 0x03));
static_assert(has_value(message_types.produce_open, 0x04));
static_assert(has_value(message_types.produce, 0x05));
static_assert(has_value(message_types.subscribe, 0x06));
static_assert(has_value(message_types.ready, 0x07));
static_assert(has_value(message_types.commit, 0x08));
static_assert(has_value(message_types.disconnect, 0x09));
static_assert(has_value(message_types.ok, 0x81));
static_assert(has_value(message_types.err, 0x82));
static_assert(has_value(message_types.topics, 0x83));
static_assert(has_value(message_types.client_info, 0x84));
static_assert(has_value(message_types.deliver, 0x90));
static_assert(has_value(message_types.shutdown, 0x91));

int	main(void)
{
	return (0);
}
