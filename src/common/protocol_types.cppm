// Wire codes from PROTOCOL.md, section 3. A change here is a protocol change.
export module protocol_types;

import std;

export enum class MessageType : std::uint8_t {
    // Requests: client -> server, main FIFO
    Create = 0x01,
    List = 0x02,
    Info = 0x03,
    ProduceOpen = 0x04,
    Produce = 0x05,
    Subscribe = 0x06,
    Ready = 0x07,
    Commit = 0x08,
    Disconnect = 0x09,
    // Replies: server -> client, reply FIFO
    Ok = 0x81,
    Err = 0x82,
    Topics = 0x83,
    ClientInfo = 0x84,
    // Deliveries: server -> consumer, consumer FIFO
    Deliver = 0x90,
    Shutdown = 0x91,
};

export enum class ErrorType : std::uint8_t {
    TopicExists = 1,
    TopicNotFound = 2,
    ClientNotFound = 3,
    ClientBusy = 4,
    TooLarge = 5,
    ShuttingDown = 6,
    BadRequest = 7,
};
