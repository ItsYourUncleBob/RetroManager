// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "Scraper/Cache/QtDateTime.h"
#include "Scraper/Cache/QtStreamReader.h"
#include "Scraper/Cache/QtStreamWriter.h"
#include "Scraper/Cache/Utf16Text.h"

using namespace RetroManager;

namespace
{

std::string Hex(const std::string& bytes)
{
    static constexpr char Digits[] = "0123456789abcdef";
    std::string text;
    for (const char c : bytes)
    {
        text += Digits[(static_cast<unsigned char>(c) >> 4) & 0xF];
        text += Digits[static_cast<unsigned char>(c) & 0xF];
    }
    return text;
}

} // namespace

TEST_CASE("QtStreamWriter writes the QDataStream bytes (big-endian)")
{
    QtStreamWriter writer;
    writer.WriteBool(true);
    writer.WriteI32(-2);
    writer.WriteU32(0x01020304u);
    writer.WriteI64(-1);
    writer.WriteU64(0x0102030405060708ull);
    CHECK(Hex(writer.Bytes()) == "01"
                                 "fffffffe"
                                 "01020304"
                                 "ffffffffffffffff"
                                 "0102030405060708");

    QtStreamWriter strings;
    strings.WriteString(CacheString("Ab"));
    strings.WriteString(CacheString::Null());
    strings.WriteString(CacheString(""));
    CHECK(Hex(strings.Bytes()) == "00000004" "00410062" "ffffffff" "00000000");
}

TEST_CASE("QtStreamReader reads what the writer wrote, null and empty strings stay different")
{
    QtStreamWriter writer;
    writer.WriteBool(false);
    writer.WriteBool(true);
    writer.WriteU8(200);
    writer.WriteI32(-123456);
    writer.WriteU32(4000000000u);
    writer.WriteI64(-9000000000000ll);
    writer.WriteU64(18000000000000000000ull);
    writer.WriteString(CacheString::Null());
    writer.WriteString(CacheString(""));
    writer.WriteString(CacheString("plain"));
    writer.WriteString(CacheString("caf\xC3\xA9 \xF0\x9F\x8E\xAE \xE6\x97\xA5\xE6\x9C\xAC"));
    QtDateTime when;
    when.julianDay = 2461000;
    when.milliseconds = 1234;
    when.spec = QtDateTime::SpecOffset;
    when.offsetSeconds = -18000;
    writer.WriteDateTime(when);
    writer.WriteDateTime(QtDateTime());
    writer.WriteCount(7);

    QtStreamReader reader(writer.Bytes());
    CHECK(reader.ReadBool() == false);
    CHECK(reader.ReadBool() == true);
    CHECK(reader.ReadU8() == 200);
    CHECK(reader.ReadI32() == -123456);
    CHECK(reader.ReadU32() == 4000000000u);
    CHECK(reader.ReadI64() == -9000000000000ll);
    CHECK(reader.ReadU64() == 18000000000000000000ull);
    const CacheString null = reader.ReadString();
    CHECK(null.isNull);
    const CacheString empty = reader.ReadString();
    CHECK_FALSE(empty.isNull);
    CHECK(empty.text.empty());
    CHECK(reader.ReadString().text == "plain");
    CHECK(reader.ReadString().text == "caf\xC3\xA9 \xF0\x9F\x8E\xAE \xE6\x97\xA5\xE6\x9C\xAC");
    CHECK(reader.ReadDateTime() == when);
    const QtDateTime invalid = reader.ReadDateTime();
    CHECK_FALSE(invalid.IsValid());
    CHECK(reader.ReadCount(0) == 7);
    CHECK(reader.Ok());
    CHECK(reader.AtEnd());
}

TEST_CASE("A non-BMP character is a surrogate pair of four bytes on disk")
{
    QtStreamWriter writer;
    writer.WriteString(CacheString("\xF0\x9F\x8E\xAE"));
    CHECK(Hex(writer.Bytes()) == "00000004" "d83c" "dfae");
}

TEST_CASE("UTF-16 text converts to UTF-8 and back without losing a code unit, unpaired surrogates included")
{
    // High surrogate alone, low surrogate alone, a reversed pair, a pair, a BMP character, a high surrogate at the end.
    const std::string units("\xD8\x00" "\xDC\x00" "\xDC\x00\xD8\x00" "\xD8\x3C\xDF\xAE" "\x00\x41" "\xD8\x3C", 16);
    const std::string text = Utf16Text::FromUtf16BigEndian(units);
    std::string back;
    Utf16Text::AppendUtf16BigEndian(back, text);
    CHECK(back == units);
    CHECK(Utf16Text::Utf16ByteLength(text) == units.size());

    // Through a stream: the same bytes come out that went in.
    std::string stream("\x00\x00\x00\x10", 4);
    stream += units;
    QtStreamReader reader(stream);
    const CacheString string = reader.ReadString();
    REQUIRE(reader.Ok());
    QtStreamWriter writer;
    writer.WriteString(string);
    CHECK(writer.Bytes() == stream);
}

TEST_CASE("Every 16-bit code unit survives the conversion")
{
    std::string units;
    for (unsigned unit = 0; unit < 0x10000; ++unit)
    {
        units += static_cast<char>(unit >> 8);
        units += static_cast<char>(unit & 0xFF);
    }
    const std::string text = Utf16Text::FromUtf16BigEndian(units);
    std::string back;
    Utf16Text::AppendUtf16BigEndian(back, text);
    CHECK(back == units);
}

TEST_CASE("Text that is not UTF-8 is written with replacement characters")
{
    std::string back;
    Utf16Text::AppendUtf16BigEndian(back, "a\xFF" "b");
    CHECK(back == std::string("\x00\x61\xFF\xFD\x00\x62", 6));
}

TEST_CASE("QtStreamReader reports truncation with the byte offset and never reads past the end")
{
    QtStreamWriter writer;
    writer.WriteI32(5);
    writer.WriteString(CacheString("hello"));
    const std::string bytes = writer.Bytes();
    for (std::size_t length = 0; length < bytes.size(); ++length)
    {
        QtStreamReader reader(std::string_view(bytes).substr(0, length));
        reader.ReadI32();
        reader.ReadString();
        CHECK_FALSE(reader.Ok());
        CHECK(reader.Offset() <= length);
        CHECK(reader.Status().error().Message().find("at byte offset") != std::string_view::npos);
    }
    QtStreamReader whole(bytes);
    whole.ReadI32();
    whole.ReadString();
    CHECK(whole.Ok());
}

TEST_CASE("QtStreamReader failure is sticky and reports the first problem")
{
    QtStreamReader reader(std::string_view("\x00\x00", 2));
    CHECK(reader.ReadU32() == 0);
    CHECK_FALSE(reader.Ok());
    const std::string first(reader.Status().error().Message());
    CHECK(reader.ReadU64() == 0);
    CHECK(reader.ReadString().isNull);
    CHECK(std::string(reader.Status().error().Message()) == first);
}

TEST_CASE("Bogus lengths are errors, not allocations")
{
    SUBCASE("a string longer than the data")
    {
        QtStreamReader reader(std::string_view("\x7F\xFF\xFF\xFE" "ab", 6));
        reader.ReadString();
        CHECK_FALSE(reader.Ok());
        CHECK(reader.Status().error().Message().find("string length") != std::string_view::npos);
    }
    SUBCASE("an odd string length")
    {
        QtStreamReader reader(std::string_view("\x00\x00\x00\x03" "abc", 7));
        reader.ReadString();
        CHECK_FALSE(reader.Ok());
        CHECK(reader.Status().error().Message().find("odd") != std::string_view::npos);
    }
    SUBCASE("a count that cannot fit")
    {
        QtStreamReader reader(std::string_view("\xFF\xFF\xFF\xF0" "abcd", 8));
        CHECK(reader.ReadCount(4) == 0);
        CHECK_FALSE(reader.Ok());
    }
    SUBCASE("an unsupported time specification")
    {
        QtStreamWriter writer;
        writer.WriteI64(2461000);
        writer.WriteU32(0);
        writer.WriteU8(3);
        QtStreamReader reader(writer.Bytes());
        reader.ReadDateTime();
        CHECK_FALSE(reader.Ok());
    }
}

TEST_CASE("QtDateTime prints a plausible date and counts calendar days")
{
    QtDateTime when;
    when.julianDay = 2440588; // 1970-01-01
    when.milliseconds = 3'723'004;
    CHECK(when.ToString() == "1970-01-01T01:02:03.004");
    when.julianDay = 2461042;
    CHECK(when.ToString().starts_with("2026-01-01T01:02:03"));
    QtDateTime later = when;
    later.julianDay += 10;
    CHECK(when.DaysTo(later) == 10);
    when.spec = QtDateTime::SpecUtc;
    CHECK(when.ToString().back() == 'Z');
    CHECK(QtDateTime().ToString() == "invalid");
    const QtDateTime now = QtDateTime::NowLocal();
    CHECK(now.IsValid());
    CHECK(now.ToString().starts_with("20"));
}
