// Decoder for the field types of PROTOCOL.md section 2, the counterpart of ByteWriter.
export module byte_reader;

import std;
import protocol_constants;

// Reads protocol fields from the front of a received payload.
// A get_* that would read past the end returns nothing and leaves the cursor where it was,
// so the server can answer ERR BAD_REQUEST without having read past the buffer.
//
// get_str() and get_bytes() return views into the buffer: the buffer must outlive them.
export class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> buffer) : buffer_{buffer} {}

    [[nodiscard]] std::optional<std::uint8_t> get_u8() { return get_integer<std::uint8_t>(); }
    [[nodiscard]] std::optional<std::uint16_t> get_u16() { return get_integer<std::uint16_t>(); }
    [[nodiscard]] std::optional<std::uint32_t> get_u32() { return get_integer<std::uint32_t>(); }

    // str: [u16 len][UTF-8 bytes], no terminating zero
    [[nodiscard]] std::optional<std::string_view> get_str() {
        const auto data = get_bytes();
        if (!data) {
            return std::nullopt;
        }
        return std::string_view{reinterpret_cast<const char*>(data->data()), data->size()};
    }

    // bytes: [u16 len][data]
    [[nodiscard]] std::optional<std::span<const std::byte>> get_bytes() {
        if (remaining() < kStrLenFieldSize) {
            return std::nullopt;
        }
        const std::size_t size = read_little_endian<std::uint16_t>(position_);
        if (remaining() - kStrLenFieldSize < size) {
            return std::nullopt;
        }
        const auto data = buffer_.subspan(position_ + kStrLenFieldSize, size);
        position_ += kStrLenFieldSize + size;
        return data;
    }

    std::size_t remaining() const { return buffer_.size() - position_; }

    // A decoder checks this after the last field, to reject trailing bytes.
    bool at_end() const { return remaining() == 0; }

private:
    template <typename T>
    std::optional<T> get_integer() {
        // Fields are u8/u16/u32 (PROTOCOL.md section 3), and the shifts below assume unsigned.
        static_assert(std::is_unsigned_v<T>, "get_integer takes an unsigned integer");
        if (remaining() < sizeof(T)) {
            return std::nullopt;
        }
        const T value = read_little_endian<T>(position_);
        position_ += sizeof(T);
        return value;
    }

    // Shifts put each byte in place from the lowest one up, so the result is the same
    // whatever the byte order of the host.
    template <typename T>
    T read_little_endian(std::size_t offset) const {
        T value = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            value |= static_cast<T>(std::to_integer<T>(buffer_[offset + i]) << (8 * i));
        }
        return value;
    }

    std::span<const std::byte> buffer_;
    std::size_t position_ = 0;
};
