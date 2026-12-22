#include "Support/TestZipWriter.h"

#include <algorithm>

#include "Crc32.h"
#include "Support/TestBytes.h"

namespace RetroManagerTests
{

namespace
{

void Append16(std::vector<std::byte>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::byte>(value & 0xFF));
    out.push_back(static_cast<std::byte>(value >> 8));
}

void Append32(std::vector<std::byte>& out, std::uint32_t value)
{
    Append16(out, static_cast<std::uint16_t>(value & 0xFFFF));
    Append16(out, static_cast<std::uint16_t>(value >> 16));
}

void AppendText(std::vector<std::byte>& out, const std::string& text)
{
    for (const char c : text)
        out.push_back(static_cast<std::byte>(c));
}

// The bytes as a raw deflate stream made of stored blocks (at most 65535 bytes each; an empty input is one empty final block).
std::vector<std::byte> DeflateStored(const std::vector<std::byte>& bytes)
{
    std::vector<std::byte> out;
    std::size_t offset = 0;
    do
    {
        const std::size_t count = std::min<std::size_t>(65535, bytes.size() - offset);
        const bool last = offset + count >= bytes.size();
        out.push_back(static_cast<std::byte>(last ? 1 : 0));
        Append16(out, static_cast<std::uint16_t>(count));
        Append16(out, static_cast<std::uint16_t>(~count & 0xFFFF));
        out.insert(out.end(), bytes.begin() + static_cast<std::ptrdiff_t>(offset), bytes.begin() + static_cast<std::ptrdiff_t>(offset + count));
        offset += count;
    } while (offset < bytes.size());
    return out;
}

struct Written
{
    std::uint32_t crc = 0;
    std::uint32_t compressedSize = 0;
    std::uint32_t size = 0;
    std::uint16_t method = 0;
    std::uint32_t offset = 0;
};

} // namespace

std::vector<std::byte> TestZipWriter::Build(const std::vector<TestZipItem>& items)
{
    std::vector<std::byte> out;
    std::vector<Written> written;
    for (const TestZipItem& item : items)
    {
        Written w;
        const std::vector<std::byte> empty;
        const std::vector<std::byte>& plain = item.isDirectory ? empty : item.bytes;
        w.crc = TestBytes::Crc32(plain);
        w.size = static_cast<std::uint32_t>(plain.size());
        w.method = item.deflated && !item.isDirectory ? 8 : 0;
        const std::vector<std::byte> data = w.method == 8 ? DeflateStored(plain) : plain;
        w.compressedSize = static_cast<std::uint32_t>(data.size());
        w.offset = static_cast<std::uint32_t>(out.size());
        Append32(out, 0x04034B50);
        Append16(out, 20);
        Append16(out, 0x0800); // names are UTF-8
        Append16(out, w.method);
        Append16(out, 0);
        Append16(out, 0x21); // 1980-01-01
        Append32(out, w.crc);
        Append32(out, w.compressedSize);
        Append32(out, w.size);
        Append16(out, static_cast<std::uint16_t>(item.name.size()));
        Append16(out, 0);
        AppendText(out, item.name);
        out.insert(out.end(), data.begin(), data.end());
        written.push_back(w);
    }
    const std::uint32_t directoryOffset = static_cast<std::uint32_t>(out.size());
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        const Written& w = written[i];
        Append32(out, 0x02014B50);
        Append16(out, 20);
        Append16(out, 20);
        Append16(out, 0x0800);
        Append16(out, w.method);
        Append16(out, 0);
        Append16(out, 0x21);
        Append32(out, w.crc);
        Append32(out, w.compressedSize);
        Append32(out, w.size);
        Append16(out, static_cast<std::uint16_t>(items[i].name.size()));
        Append16(out, 0);
        Append16(out, 0);
        Append16(out, 0);
        Append16(out, 0);
        Append32(out, items[i].isDirectory ? 0x10 : 0);
        Append32(out, w.offset);
        AppendText(out, items[i].name);
    }
    const std::uint32_t directorySize = static_cast<std::uint32_t>(out.size()) - directoryOffset;
    Append32(out, 0x06054B50);
    Append16(out, 0);
    Append16(out, 0);
    Append16(out, static_cast<std::uint16_t>(items.size()));
    Append16(out, static_cast<std::uint16_t>(items.size()));
    Append32(out, directorySize);
    Append32(out, directoryOffset);
    Append16(out, 0);
    return out;
}

std::vector<std::byte> TestZipWriter::SingleEntry(const std::string& name, const std::vector<std::byte>& bytes, bool deflated)
{
    TestZipItem item;
    item.name = name;
    item.bytes = bytes;
    item.deflated = deflated;
    return Build({item});
}

} // namespace RetroManagerTests
