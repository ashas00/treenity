#include <gtest/gtest.h>

import std;
import protocol_constants;
import record_reader;

namespace {

std::vector<std::byte> bytes(std::string_view text) {
    const auto view = std::as_bytes(std::span{text});
    return {view.begin(), view.end()};
}

// The int32 of the raw format, written byte by byte: little-endian on any machine.
std::string raw_size(std::int32_t size) {
    const auto bits = static_cast<std::uint32_t>(size);
    std::string field;
    for (int shift = 0; shift < 32; shift += 8) {
        field.push_back(static_cast<char>((bits >> shift) & 0xFF));
    }
    return field;
}

std::string raw_field(std::string_view data) {
    return raw_size(static_cast<std::int32_t>(data.size())) + std::string{data};
}

// Reads the whole input. The error, if any, comes after the records read before it.
struct ReadResult {
    std::vector<Record> records;
    std::string error;
};

ReadResult read_all(const std::string& text, bool raw) {
    std::istringstream input{text};
    RecordReader reader{input, raw};
    ReadResult result;
    while (true) {
        auto record = reader.next();
        if (!record) {
            result.error = record.error();
            return result;
        }
        if (!*record) {
            return result;
        }
        result.records.push_back(std::move(**record));
    }
}

ReadResult read_text(const std::string& text) { return read_all(text, false); }
ReadResult read_raw(const std::string& data) { return read_all(data, true); }

}  // namespace

TEST(RecordReaderTest, TextRecordsAreSplitAtTheFirstColon) {
    const auto result = read_text("user.create:{\"age\":25}\na:b:c\n");
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(result.records, (std::vector<Record>{{bytes("user.create"), bytes("{\"age\":25}")},
                                                   {bytes("a"), bytes("b:c")}}));
}

TEST(RecordReaderTest, TextKeyAndValueMayBeEmpty) {
    const auto result = read_text(":value\nkey:\n:\n");
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(result.records, (std::vector<Record>{{{}, bytes("value")}, {bytes("key"), {}}, {{}, {}}}));
}

TEST(RecordReaderTest, LastTextLineMayEndWithoutNewline) {
    const auto result = read_text("a:1\nb:2");
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(result.records, (std::vector<Record>{{bytes("a"), bytes("1")}, {bytes("b"), bytes("2")}}));
}

TEST(RecordReaderTest, EmptyInputHasNoRecords) {
    for (const bool raw : {false, true}) {
        const auto result = read_all("", raw);
        EXPECT_EQ(result.error, "");
        EXPECT_TRUE(result.records.empty());
    }
}

TEST(RecordReaderTest, LineWithoutColonIsNamed) {
    const auto result = read_text("a:1\nno colon\nb:2\n");
    EXPECT_EQ(result.records.size(), 1U);
    EXPECT_TRUE(result.error.starts_with("line 2:")) << result.error;
}

TEST(RecordReaderTest, EmptyLineIsNotARecord) {
    const auto result = read_text("a:1\n\nb:2\n");
    EXPECT_EQ(result.records.size(), 1U);
    EXPECT_TRUE(result.error.starts_with("line 2:")) << result.error;
}

TEST(RecordReaderTest, TextRecordOfMaximumSizeIsAccepted) {
    const std::string value(kMaxRecordSize - 3, 'v');
    const auto result = read_text("key:" + value + "\n");
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(result.records, (std::vector<Record>{{bytes("key"), bytes(value)}}));
}

TEST(RecordReaderTest, TextRecordOverMaximumSizeIsNamed) {
    const auto result = read_text("a:1\nkey:" + std::string(kMaxRecordSize - 2, 'v') + "\n");
    EXPECT_EQ(result.records.size(), 1U);
    EXPECT_TRUE(result.error.starts_with("line 2:")) << result.error;
}

TEST(RecordReaderTest, RawRecordsHoldAnyBytes) {
    const std::string binary{"\0\n:\xff", 4};
    const auto result = read_raw(raw_field("key") + raw_field(binary) + raw_field("") + raw_field(""));
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(result.records, (std::vector<Record>{{bytes("key"), bytes(binary)}, {{}, {}}}));
}

TEST(RecordReaderTest, RawRecordCutAnywhereIsNamed) {
    const std::string whole = raw_field("a") + raw_field("1");
    const std::string second = raw_field("key") + raw_field("value");
    for (std::size_t size = 1; size < second.size(); ++size) {
        const auto result = read_raw(whole + second.substr(0, size));
        EXPECT_EQ(result.records.size(), 1U) << "cut after " << size << " bytes";
        EXPECT_TRUE(result.error.starts_with("record 2:")) << "cut after " << size << " bytes: " << result.error;
    }
}

TEST(RecordReaderTest, RawRecordOfMaximumSizeIsAccepted) {
    const std::string value(kMaxRecordSize - 3, 'v');
    const auto result = read_raw(raw_field("key") + raw_field(value));
    EXPECT_EQ(result.error, "");
    EXPECT_EQ(result.records, (std::vector<Record>{{bytes("key"), bytes(value)}}));
}

// The bytes after the size are missing on purpose: the size alone is enough to refuse the record.
TEST(RecordReaderTest, RawSizeOverTheLimitIsRefusedBeforeItsBytes) {
    const auto key = read_raw(raw_size(kMaxRecordSize + 1));
    EXPECT_TRUE(key.error.contains("over 1024 bytes")) << key.error;

    const auto value = read_raw(raw_field("key") + raw_size(kMaxRecordSize - 2));
    EXPECT_TRUE(value.error.starts_with("record 1:")) << value.error;
    EXPECT_TRUE(value.error.contains("over 1024 bytes")) << value.error;
}

TEST(RecordReaderTest, NegativeRawSizeIsAnError) {
    const auto key = read_raw(raw_size(-1));
    EXPECT_TRUE(key.error.contains("negative size -1")) << key.error;

    const auto value = read_raw(raw_field("key") + raw_size(std::numeric_limits<std::int32_t>::min()));
    EXPECT_TRUE(value.error.contains("negative size")) << value.error;
}
