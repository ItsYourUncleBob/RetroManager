#include "Scraper/Cache/QtStreamReader.h"

#include <format>
#include <utility>

#include "Scraper/Cache/Utf16Text.h"

namespace RetroManager
{

QtStreamReader::QtStreamReader(std::string_view data) : m_data(data)
{
}

std::string_view QtStreamReader::Take(std::size_t count, const char* what)
{
    if (!m_ok)
        return {};
    if (count > Remaining())
    {
        Fail(std::format("truncated: {} needs {} byte(s) but only {} remain", what, count, Remaining()));
        return {};
    }
    const std::string_view bytes = m_data.substr(m_offset, count);
    m_offset += count;
    return bytes;
}

std::uint64_t QtStreamReader::ReadBigEndian(std::size_t byteCount, const char* what)
{
    const std::string_view bytes = Take(byteCount, what);
    if (bytes.size() != byteCount)
        return 0;
    std::uint64_t value = 0;
    for (const char c : bytes)
        value = (value << 8) | static_cast<unsigned char>(c);
    return value;
}

bool QtStreamReader::ReadBool()
{
    return ReadBigEndian(1, "bool") != 0;
}

std::uint8_t QtStreamReader::ReadU8()
{
    return static_cast<std::uint8_t>(ReadBigEndian(1, "u8"));
}

std::int32_t QtStreamReader::ReadI32()
{
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(ReadBigEndian(4, "i32")));
}

std::uint32_t QtStreamReader::ReadU32()
{
    return static_cast<std::uint32_t>(ReadBigEndian(4, "u32"));
}

std::int64_t QtStreamReader::ReadI64()
{
    return static_cast<std::int64_t>(ReadBigEndian(8, "i64"));
}

std::uint64_t QtStreamReader::ReadU64()
{
    return ReadBigEndian(8, "u64");
}

CacheString QtStreamReader::ReadString()
{
    const std::size_t start = m_offset;
    const std::uint32_t length = ReadU32();
    if (!m_ok)
        return {};
    if (length == 0xFFFFFFFFu)
        return CacheString::Null();
    if (length > Remaining())
    {
        m_offset = start;
        Fail(std::format("string length {} is more than the {} byte(s) that remain", length, Remaining() - 4));
        return {};
    }
    if (length % 2 != 0)
    {
        m_offset = start;
        Fail(std::format("string byte length {} is odd", length));
        return {};
    }
    const std::string_view bytes = Take(length, "string");
    return CacheString(Utf16Text::FromUtf16BigEndian(bytes));
}

QtDateTime QtStreamReader::ReadDateTime()
{
    QtDateTime value;
    value.julianDay = ReadI64();
    value.milliseconds = ReadU32();
    value.spec = ReadU8();
    if (!m_ok)
        return {};
    if (value.spec == QtDateTime::SpecOffset)
        value.offsetSeconds = ReadI32();
    else if (value.spec != QtDateTime::SpecLocal && value.spec != QtDateTime::SpecUtc)
    {
        m_offset -= 1;
        Fail(std::format("date and time with unsupported time specification {}", static_cast<unsigned>(value.spec)));
        return {};
    }
    return m_ok ? value : QtDateTime();
}

std::uint32_t QtStreamReader::ReadCount(std::size_t minimumElementBytes)
{
    const std::size_t start = m_offset;
    const std::uint32_t count = ReadU32();
    if (!m_ok)
        return 0;
    if (minimumElementBytes != 0 && static_cast<std::uint64_t>(count) * minimumElementBytes > Remaining())
    {
        m_offset = start;
        Fail(std::format("count {} (at least {} byte(s) each) does not fit in the {} byte(s) that remain", count, minimumElementBytes,
                         Remaining() - 4));
        return 0;
    }
    return count;
}

void QtStreamReader::Fail(std::string message)
{
    if (!m_ok)
        return;
    m_ok = false;
    m_message = std::move(message);
    m_failureOffset = m_offset;
}

std::expected<void, GenericData::Error> QtStreamReader::Status() const
{
    if (m_ok)
        return {};
    return std::unexpected(GenericData::Error(std::format("at byte offset {}: {}", m_failureOffset, m_message)));
}

} // namespace RetroManager
