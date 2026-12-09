#include <cstdint>

enum class MESSAGE_TYPE : std::uint8_t
{
	CREATE = 0x01,
	LIST = 0x02,
	INFO = 0x03,
	PRODUCE_OPEN = 0x04,
	PRODUCE = 0x05,
	SUBSCRIBE = 0x06,
	READY = 0x07,
	COMMIT = 0x08,
	DISCONNECT = 0x09,
	OK = 0x81,
	ERR = 0x82,
	TOPICS = 0x83,
	CLIENT_INFO = 0x84,
	DELIVER = 0x90,
	SHUTDOWN = 0x91
};
