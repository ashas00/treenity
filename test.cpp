#include "types.cpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <type_traits>

using MessageValue = std::underlying_type_t<MESSAGE_TYPE>;
using ErrorValue = std::underlying_type_t<ERROR_TYPE>;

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

struct ErrorTypes
{
	ERROR_TYPE topic_exists;
	ERROR_TYPE topic_not_found;
	ERROR_TYPE client_not_found;
	ERROR_TYPE client_busy;
	ERROR_TYPE too_large;
	ERROR_TYPE shutting_down;
	ERROR_TYPE bad_request;
};

constexpr bool has_value(MESSAGE_TYPE type, std::uint8_t expected)
{
	return static_cast<MessageValue>(type) == static_cast<MessageValue>(expected);
}

constexpr bool has_value(ERROR_TYPE type, std::uint8_t expected)
{
	return static_cast<ErrorValue>(type) == static_cast<ErrorValue>(expected);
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

constexpr ErrorTypes error_types{
	ERROR_TYPE::TOPIC_EXISTS,
	ERROR_TYPE::TOPIC_NOT_FOUND,
	ERROR_TYPE::CLIENT_NOT_FOUND,
	ERROR_TYPE::CLIENT_BUSY,
	ERROR_TYPE::TOO_LARGE,
	ERROR_TYPE::SHUTTING_DOWN,
	ERROR_TYPE::BAD_REQUEST
};

bool	test_message_types_enum(void)
{
	assert(sizeof(MESSAGE_TYPE) == sizeof(std::uint8_t));
	assert(has_value(message_types.create, 0x01));
	assert(has_value(message_types.list, 0x02));
	assert(has_value(message_types.info, 0x03));
	assert(has_value(message_types.produce_open, 0x04));
	assert(has_value(message_types.produce, 0x05));
	assert(has_value(message_types.subscribe, 0x06));
	assert(has_value(message_types.ready, 0x07));
	assert(has_value(message_types.commit, 0x08));
	assert(has_value(message_types.disconnect, 0x09));
	assert(has_value(message_types.ok, 0x81));
	assert(has_value(message_types.err, 0x82));
	assert(has_value(message_types.topics, 0x83));
	assert(has_value(message_types.client_info, 0x84));
	assert(has_value(message_types.deliver, 0x90));
	assert(has_value(message_types.shutdown, 0x91));
	return (true);
}

bool	test_error_types_enum(void)
{
	assert(sizeof(ERROR_TYPE) == sizeof(std::uint8_t));
	assert(has_value(error_types.topic_exists, 1));
	assert(has_value(error_types.topic_not_found, 2));
	assert(has_value(error_types.client_not_found, 3));
	assert(has_value(error_types.client_busy, 4));
	assert(has_value(error_types.too_large, 5));
	assert(has_value(error_types.shutting_down, 6));
	assert(has_value(error_types.bad_request, 7));
	return (true);
}

namespace test
{
int	main(void)
{
	if (test_message_types_enum())
		std::cout << "test_message_types_enum: green\n";
	if (test_error_types_enum())
		std::cout << "test_error_types_enum: green\n";
	return (0);
}
}

int	main(void)
{
	return (test::main());
}
