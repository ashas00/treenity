// Encoder for the field types of PROTOCOL.md section 2.
export module byte_writer;

import std;
import protocol_constants;

// put_bytes() stores the field length as a u16. Every field that fits in a frame
// is shorter than that, so the cast there never loses data.
static_assert(kMaxFrameSize <= std::numeric_limits<std::uint16_t>::max());

// Appends protocol fields to a buffer that never grows past one frame.
// A put_* that does not fit returns false and leaves the buffer unchanged.
export class ByteWriter {
public:
    [[nodiscard]] bool put_u8(std::uint8_t value) { return put_integer(value); }
    [[nodiscard]] bool put_u16(std::uint16_t value) { return put_integer(value); }
    [[nodiscard]] bool put_u32(std::uint32_t value) { return put_integer(value); }

    // str: [u16 len][UTF-8 bytes], no terminating zero
    [[nodiscard]] bool put_str(std::string_view text) {
        return put_bytes(std::as_bytes(std::span{text}));
    }

    // bytes: [u16 len][data]
    [[nodiscard]] bool put_bytes(std::span<const std::byte> data) {
        if (!has_room(kStrLenFieldSize + data.size())) {
            return false;
        }
        append_little_endian(static_cast<std::uint16_t>(data.size()));
        buffer_.append_range(data);
        return true;
    }

    std::span<const std::byte> bytes() const { return buffer_; }

private:
    // buffer_ never exceeds kMaxFrameSize, so the subtraction cannot wrap around.
    bool has_room(std::size_t size) const { return size <= kMaxFrameSize - buffer_.size(); }

    template <typename T>
    bool put_integer(T value) {
        // Fields are u8/u16/u32 (PROTOCOL.md section 3), and the shifts below assume unsigned.
        static_assert(std::is_unsigned_v<T>, "put_integer takes an unsigned integer");
        if (!has_room(sizeof(T))) {
            return false;
        }
        append_little_endian(value);
        return true;
    }

    // Shifts take bytes from the lowest one up, so the result is little-endian
    // whatever the byte order of the host.
    template <typename T>
    void append_little_endian(T value) {
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            buffer_.push_back(static_cast<std::byte>(value >> (8 * i)));
        }
    }

    std::vector<std::byte> buffer_;
};
