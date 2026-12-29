// Splits the producer's input into records (subject VIII.2; PROTOCOL.md section 4, "What counts as
// a record"). It reads any std::istream, so it is tested on strings.
export module record_reader;

import std;
import byte_reader;
import protocol_constants;

export struct Record {
    std::vector<std::byte> key;
    std::vector<std::byte> value;

    bool operator==(const Record&) const = default;
};

export class RecordReader {
public:
    // raw: binary records instead of `key:body` lines. The input must outlive the reader.
    RecordReader(std::istream& input, bool raw) : input_{input}, raw_{raw} {}

    // The next record, or an empty optional when the input ends between two records. The error is
    // the reason for stderr and names the line or the record. Nothing can be read after an error.
    [[nodiscard]] std::expected<std::optional<Record>, std::string> next() {
        ++number_;
        auto record = raw_ ? next_raw() : next_text();
        // A failed read looks like the end of the input to the code below.
        if (input_.bad()) {
            return std::unexpected{"cannot read the input"};
        }
        return record;
    }

private:
    std::expected<std::optional<Record>, std::string> next_text() {
        // The ':' is on the line but not in the record.
        constexpr std::size_t kMaxLineSize = kMaxRecordSize + 1;
        std::string line;
        char character{};
        // Not std::getline: it would keep an endless line in memory before its size is checked.
        while (input_.get(character) && character != '\n') {
            if (line.size() == kMaxLineSize) {
                return too_large();
            }
            line.push_back(character);
        }
        if (!input_ && line.empty()) {
            return std::nullopt;
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) {
            return broken("no ':' after the key");
        }
        const auto bytes = std::as_bytes(std::span{line});
        const auto key = bytes.first(colon);
        const auto value = bytes.subspan(colon + 1);
        return Record{{key.begin(), key.end()}, {value.begin(), value.end()}};
    }

    std::expected<std::optional<Record>, std::string> next_raw() {
        auto key = read_field(kMaxRecordSize);
        if (!key) {
            return std::unexpected{std::move(key.error())};
        }
        if (!*key) {
            return std::nullopt;
        }
        auto value = read_field(kMaxRecordSize - (*key)->size());
        if (!value) {
            return std::unexpected{std::move(value.error())};
        }
        if (!*value) {
            return truncated();
        }
        return Record{std::move(**key), std::move(**value)};
    }

    // Reads one [size:int32][bytes] field of at most `limit` bytes. Returns an empty optional when
    // the input ends before the field starts. The size is checked before the bytes are read, so a
    // wrong one cannot make the client allocate gigabytes.
    std::expected<std::optional<std::vector<std::byte>>, std::string> read_field(std::size_t limit) {
        std::array<std::byte, sizeof(std::int32_t)> size_field{};
        const std::size_t size_read = read_bytes(size_field);
        if (size_read == 0) {
            return std::nullopt;
        }
        if (size_read < size_field.size()) {
            return truncated();
        }
        // Four bytes are always enough for a u32.
        const auto size = static_cast<std::int32_t>(*ByteReader{size_field}.get_u32());
        if (size < 0) {
            return broken(std::format("negative size {}", size));
        }
        if (std::cmp_greater(size, limit)) {
            return too_large();
        }
        std::vector<std::byte> bytes(static_cast<std::size_t>(size));
        if (read_bytes(bytes) < bytes.size()) {
            return truncated();
        }
        return bytes;
    }

    // Returns how many bytes were read: fewer than the buffer holds only if the input ended.
    std::size_t read_bytes(std::span<std::byte> buffer) {
        input_.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        return static_cast<std::size_t>(input_.gcount());
    }

    std::unexpected<std::string> broken(std::string_view reason) const {
        return std::unexpected{std::format("{} {}: {}", raw_ ? "record" : "line", number_, reason)};
    }

    std::unexpected<std::string> too_large() const {
        return broken(std::format("key and value are over {} bytes together", kMaxRecordSize));
    }

    std::unexpected<std::string> truncated() const {
        return broken("the input ends in the middle of it");
    }

    std::istream& input_;
    bool raw_;
    std::size_t number_ = 0;  // of the record being read, from 1
};
