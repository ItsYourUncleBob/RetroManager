#include "Scraper/Cache/QtStreamWriter.h"

#include <limits>
#include <stdexcept>

#include "Scraper/Cache/Utf16Text.h"

namespace RetroManager
{

void QtStreamWriter::WriteBigEndian(std::uint64_t value, int byteCount)
{
    for (int shift = (byteCount - 1) * 8; shift >= 0; shift -= 8)
        m_bytes += static_cast<char>((value >> shift) & 0xFF);
}

void QtStreamWriter::WriteBool(bool value)
{
    m_bytes += static_cast<char>(value ? 1 : 0);
}

void QtStreamWriter::WriteU8(std::uint8_t value)
{
    m_bytes += static_cast<char>(value);
}

void QtStreamWriter::WriteI32(std::int32_t value)
{
    WriteBigEndian(static_cast<std::uint32_t>(value), 4);
}

void QtStreamWriter::WriteU32(std::uint32_t value)
{
    WriteBigEndian(value, 4);
}

void QtStreamWriter::WriteI64(std::int64_t value)
{
    WriteBigEndian(static_cast<std::uint64_t>(value), 8);
}

void QtStreamWriter::WriteU64(std::uint64_t value)
{
    WriteBigEndian(value, 8);
}

void QtStreamWriter::WriteString(const CacheString& value)
{
    if (value.isNull)
    {
        WriteU32(0xFFFFFFFFu);
        return;
    }
    WriteU32(static_cast<std::uint32_t>(Utf16Text::Utf16ByteLength(value.text)));
    Utf16Text::AppendUtf16BigEndian(m_bytes, value.text);
}

void QtStreamWriter::WriteDateTime(const QtDateTime& value)
{
    WriteI64(value.julianDay);
    WriteU32(value.milliseconds);
    WriteU8(value.spec);
    if (value.spec == QtDateTime::SpecOffset)
        WriteI32(value.offsetSeconds);
}

void QtStreamWriter::WriteCount(std::size_t count)
{
    if (count > std::numeric_limits<std::uint32_t>::max())
        throw std::length_error("QtStreamWriter: count does not fit in 32 bits");
    WriteU32(static_cast<std::uint32_t>(count));
}

} // namespace RetroManager
