#include "Scraper/LaunchBox/LaunchBoxImageIndex.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <format>
#include <fstream>

#include "Path.h"
#include "Scraper/LaunchBox/LaunchBoxNameKey.h"
#include "Scraper/LaunchBox/LaunchBoxRegions.h"

namespace RetroManager
{

namespace
{

using GenericData::Error;

static_assert(std::endian::native == std::endian::little, "the index file is little endian, written and read as the memory is");

constexpr char Magic[4] = {'R', 'M', 'L', 'B'};
constexpr std::uint32_t EndMarker = 0x21444E45; // "END!"

enum SectionId : std::uint32_t
{
    TypesSection = 1,
    RegionsSection = 2,
    GamesSection = 3,
    ArcadeSection = 4,
    ImagesSection = 5
};

constexpr int RegionCount = 5;

class Writer
{
public:
    explicit Writer(const std::filesystem::path& file) : m_out(file, std::ios::binary | std::ios::trunc) {}
    bool IsOpen() const { return m_out.is_open(); }
    bool Finish()
    {
        m_out.flush();
        const bool good = m_out.good();
        m_out.close();
        return good;
    }
    template <class T>
    void Value(const T& value)
    {
        Bytes(&value, sizeof(T));
    }
    void Bytes(const void* data, std::size_t size) { m_out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size)); }
    template <class T>
    void Array(const std::vector<T>& values)
    {
        Bytes(values.data(), values.size() * sizeof(T));
    }
    static std::uint64_t StringsSize(const std::vector<std::string>& names)
    {
        std::uint64_t size = 4;
        for (const std::string& name : names)
            size += 4 + name.size();
        return size;
    }
    void Strings(const std::vector<std::string>& names)
    {
        Value(static_cast<std::uint32_t>(names.size()));
        for (const std::string& name : names)
        {
            Value(static_cast<std::uint32_t>(name.size()));
            Bytes(name.data(), name.size());
        }
    }
    void SectionHeader(std::uint32_t id, std::uint64_t length)
    {
        Value(id);
        Value(static_cast<std::uint32_t>(0));
        Value(length);
    }
    void Table(std::uint32_t id, const LaunchBoxKeyTable& table)
    {
        SectionHeader(id, 16 + table.Pool().size() + table.Entries().size() * sizeof(LaunchBoxKeyTable::Entry));
        Value(static_cast<std::uint64_t>(table.Pool().size()));
        Value(static_cast<std::uint64_t>(table.Entries().size()));
        Bytes(table.Pool().data(), table.Pool().size());
        Array(table.Entries());
    }

private:
    std::ofstream m_out;
};

class Reader
{
public:
    explicit Reader(const std::filesystem::path& file) : m_in(file, std::ios::binary)
    {
        std::error_code ec;
        const std::uintmax_t size = std::filesystem::file_size(file, ec);
        m_remaining = ec ? 0 : size;
    }
    bool IsOpen() const { return m_in.is_open(); }
    std::uint64_t Remaining() const { return m_remaining; }
    bool Bytes(void* data, std::uint64_t size)
    {
        if (size > m_remaining)
            return false;
        m_in.read(static_cast<char*>(data), static_cast<std::streamsize>(size));
        if (!m_in)
            return false;
        m_remaining -= size;
        return true;
    }
    template <class T>
    bool Value(T& value)
    {
        return Bytes(&value, sizeof(T));
    }
    // `count` elements; the count is checked against what is left before anything is allocated.
    template <class T>
    bool Array(std::vector<T>& values, std::uint64_t count)
    {
        if (count > m_remaining / sizeof(T))
            return false;
        values.resize(static_cast<std::size_t>(count));
        return Bytes(values.data(), count * sizeof(T));
    }
    bool Skip(std::uint64_t size)
    {
        if (size > m_remaining)
            return false;
        m_in.seekg(static_cast<std::streamoff>(size), std::ios::cur);
        m_remaining -= size;
        return static_cast<bool>(m_in);
    }
    bool Strings(std::vector<std::string>& names)
    {
        std::uint32_t count = 0;
        if (!Value(count) || count > m_remaining / 4)
            return false;
        names.clear();
        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t length = 0;
            if (!Value(length) || length > m_remaining)
                return false;
            std::string name(length, '\0');
            if (!Bytes(name.data(), length))
                return false;
            names.push_back(std::move(name));
        }
        return true;
    }
    bool Table(LaunchBoxKeyTable& table)
    {
        std::uint64_t poolSize = 0;
        std::uint64_t entryCount = 0;
        if (!Value(poolSize) || !Value(entryCount) || poolSize > m_remaining)
            return false;
        std::string pool(static_cast<std::size_t>(poolSize), '\0');
        std::vector<LaunchBoxKeyTable::Entry> entries;
        if (!Bytes(pool.data(), poolSize) || !Array(entries, entryCount))
            return false;
        return table.Assign(std::move(pool), std::move(entries));
    }

private:
    std::ifstream m_in;
    std::uint64_t m_remaining = 0;
};

} // namespace

LaunchBoxImageIndex::LaunchBoxImageIndex(Parts parts) : m_parts(std::move(parts))
{
    m_regionMasks.resize(m_parts.regionNames.size());
    for (std::size_t r = 0; r < m_parts.regionNames.size(); ++r)
    {
        std::uint8_t mask = 0;
        for (int region = 0; region < RegionCount; ++region)
        {
            if (LaunchBoxRegions::Matches(static_cast<RegionEnum>(region), m_parts.regionNames[r]))
                mask = static_cast<std::uint8_t>(mask | (1u << region));
        }
        m_regionMasks[r] = mask;
    }
}

std::expected<std::shared_ptr<const LaunchBoxImageIndex>, Error> LaunchBoxImageIndex::Create(Parts parts)
{
    if (parts.regionNames.empty() || !parts.regionNames[0].empty() || parts.typeNames.size() > 255 || parts.regionNames.size() > 255)
        return std::unexpected(Error("the LaunchBox index has bad type or region names"));
    if (parts.groupStart.size() != parts.groupIds.size() + 1 || parts.groupStart.front() != 0 || parts.groupStart.back() != parts.images.size())
        return std::unexpected(Error("the LaunchBox index has a bad group table"));
    for (std::size_t i = 0; i < parts.groupIds.size(); ++i)
    {
        if (parts.groupStart[i] >= parts.groupStart[i + 1] || (i > 0 && parts.groupIds[i] <= parts.groupIds[i - 1]))
            return std::unexpected(Error("the LaunchBox index has a bad group table"));
    }
    for (const Image& image : parts.images)
    {
        if (static_cast<std::uint64_t>(image.nameOffset) + image.nameLength > parts.namePool.size() || image.type >= parts.typeNames.size() ||
            image.region >= parts.regionNames.size())
            return std::unexpected(Error("the LaunchBox index has a bad image record"));
    }
    return std::shared_ptr<const LaunchBoxImageIndex>(new LaunchBoxImageIndex(std::move(parts)));
}

std::int32_t LaunchBoxImageIndex::FindGame(std::string_view platform, std::string_view normalisedName) const
{
    return m_parts.games.Find(LaunchBoxNameKey::GameKey(platform, normalisedName));
}

std::span<const LaunchBoxImageIndex::Image> LaunchBoxImageIndex::ImagesOf(std::int32_t databaseId) const
{
    const auto found = std::lower_bound(m_parts.groupIds.begin(), m_parts.groupIds.end(), databaseId);
    if (found == m_parts.groupIds.end() || *found != databaseId)
        return {};
    const std::size_t group = static_cast<std::size_t>(found - m_parts.groupIds.begin());
    return std::span<const Image>(m_parts.images).subspan(m_parts.groupStart[group], m_parts.groupStart[group + 1] - m_parts.groupStart[group]);
}

int LaunchBoxImageIndex::FindType(std::string_view typeName) const
{
    for (std::size_t i = 0; i < m_parts.typeNames.size(); ++i)
    {
        if (m_parts.typeNames[i] == typeName)
            return static_cast<int>(i);
    }
    return -1;
}

bool LaunchBoxImageIndex::RegionMatches(const Image& image, RegionEnum region) const
{
    return (m_regionMasks[image.region] & (1u << static_cast<int>(region))) != 0;
}

std::expected<void, Error> LaunchBoxImageIndex::Save(const std::filesystem::path& file) const
{
    std::filesystem::path part = file;
    part += ".part";
    Writer out(part);
    if (!out.IsOpen())
        return std::unexpected(Error(std::format("cannot write {}", GenericData::Path::ToNativeUtf8(part))));
    out.Bytes(Magic, sizeof(Magic));
    out.Value(FormatVersion);
    out.Value(static_cast<std::uint32_t>(5));
    out.Value(m_parts.stamp.metadataSize);
    out.Value(m_parts.stamp.metadataTime);
    out.Value(m_parts.stamp.filesSize);
    out.Value(m_parts.stamp.filesTime);
    out.SectionHeader(TypesSection, Writer::StringsSize(m_parts.typeNames));
    out.Strings(m_parts.typeNames);
    out.SectionHeader(RegionsSection, Writer::StringsSize(m_parts.regionNames));
    out.Strings(m_parts.regionNames);
    out.Table(GamesSection, m_parts.games);
    out.Table(ArcadeSection, m_parts.arcade);
    out.SectionHeader(ImagesSection, 24 + m_parts.groupIds.size() * 4 + m_parts.groupStart.size() * 4 + m_parts.images.size() * sizeof(Image) + m_parts.namePool.size());
    out.Value(static_cast<std::uint64_t>(m_parts.groupIds.size()));
    out.Value(static_cast<std::uint64_t>(m_parts.images.size()));
    out.Value(static_cast<std::uint64_t>(m_parts.namePool.size()));
    out.Array(m_parts.groupIds);
    out.Array(m_parts.groupStart);
    out.Array(m_parts.images);
    out.Bytes(m_parts.namePool.data(), m_parts.namePool.size());
    out.Value(EndMarker);
    if (!out.Finish())
    {
        std::error_code ignored;
        std::filesystem::remove(part, ignored);
        return std::unexpected(Error(std::format("cannot write {} (is the disk full?)", GenericData::Path::ToNativeUtf8(file))));
    }
    std::error_code ec;
    std::filesystem::rename(part, file, ec);
    if (ec)
    {
        std::filesystem::remove(part, ec);
        return std::unexpected(Error(std::format("cannot replace {}", GenericData::Path::ToNativeUtf8(file))));
    }
    return {};
}

std::expected<std::shared_ptr<const LaunchBoxImageIndex>, Error> LaunchBoxImageIndex::Load(const std::filesystem::path& file, const LaunchBoxFiles::Stamp* expected)
{
    Reader in(file);
    if (!in.IsOpen())
        return std::unexpected(Error(std::format("cannot read {}", GenericData::Path::ToNativeUtf8(file))));
    const Error damaged(std::format("{} is damaged", GenericData::Path::ToNativeUtf8(file)));
    char magic[4] = {};
    std::uint32_t version = 0;
    std::uint32_t sections = 0;
    Parts parts;
    if (!in.Bytes(magic, 4) || std::memcmp(magic, Magic, 4) != 0 || !in.Value(version))
        return std::unexpected(damaged);
    if (version != FormatVersion)
        return std::unexpected(Error(std::format("{} has version {}, this program reads {}", GenericData::Path::ToNativeUtf8(file), version, FormatVersion)));
    if (!in.Value(sections) || !in.Value(parts.stamp.metadataSize) || !in.Value(parts.stamp.metadataTime) || !in.Value(parts.stamp.filesSize) ||
        !in.Value(parts.stamp.filesTime))
        return std::unexpected(damaged);
    if (expected != nullptr && !(*expected == parts.stamp))
        return std::unexpected(Error("the LaunchBox index was made from other data"));

    unsigned found = 0;
    for (std::uint32_t s = 0; s < sections; ++s)
    {
        std::uint32_t id = 0;
        std::uint32_t reserved = 0;
        std::uint64_t length = 0;
        if (!in.Value(id) || !in.Value(reserved) || !in.Value(length) || length > in.Remaining())
            return std::unexpected(damaged);
        const std::uint64_t before = in.Remaining();
        bool ok = true;
        switch (id)
        {
            case TypesSection:
                ok = in.Strings(parts.typeNames);
                break;
            case RegionsSection:
                ok = in.Strings(parts.regionNames);
                break;
            case GamesSection:
                ok = in.Table(parts.games);
                break;
            case ArcadeSection:
                ok = in.Table(parts.arcade);
                break;
            case ImagesSection:
            {
                std::uint64_t groups = 0;
                std::uint64_t images = 0;
                std::uint64_t poolSize = 0;
                ok = in.Value(groups) && in.Value(images) && in.Value(poolSize) && in.Array(parts.groupIds, groups) && in.Array(parts.groupStart, groups + 1) &&
                     in.Array(parts.images, images) && poolSize <= in.Remaining();
                if (ok)
                {
                    parts.namePool.resize(static_cast<std::size_t>(poolSize));
                    ok = in.Bytes(parts.namePool.data(), poolSize);
                }
                break;
            }
            default:
                ok = in.Skip(length);
                break;
        }
        // A section holds exactly the bytes its header says (a later version may add fields at its end, which is skipped).
        if (!ok || before - in.Remaining() > length)
            return std::unexpected(damaged);
        if (!in.Skip(length - (before - in.Remaining())))
            return std::unexpected(damaged);
        if (id >= TypesSection && id <= ImagesSection)
            found |= 1u << id;
    }
    std::uint32_t end = 0;
    if (found != 0b111110u || !in.Value(end) || end != EndMarker)
        return std::unexpected(damaged);
    std::expected<std::shared_ptr<const LaunchBoxImageIndex>, Error> index = Create(std::move(parts));
    if (!index)
        return std::unexpected(index.error().WithContext(GenericData::Path::ToNativeUtf8(file)));
    return index;
}

} // namespace RetroManager
