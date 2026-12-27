#include "Scraper/Cache/ScreenScraperShard.h"

#include <format>

#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/QtStreamReader.h"
#include "Scraper/Cache/QtStreamWriter.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

// A game: 3 strings, a date and time (13 bytes), a bool, a count.
constexpr std::size_t MinimumGameBytes = 3 * 4 + 4 + 13 + 1 + 4;
// A media entry: 8 strings and a u64.
constexpr std::size_t MediaEntryBytes = 8 * 4 + 8;

} // namespace

ScreenScraperShard::ScreenScraperShard(std::filesystem::path file) : m_file(std::move(file))
{
}

std::expected<void, Error> ScreenScraperShard::Load()
{
    m_entries.clear();
    m_byName.clear();
    m_loadedVersion = 0;
    m_discarded = false;
    m_dirty = false;
    m_loadError.reset();
    std::error_code code;
    if (!std::filesystem::exists(m_file, code))
        return {};
    std::expected<std::string, Error> bytes = CacheFileIo::ReadAll(m_file);
    if (!bytes)
    {
        m_loadError = bytes.error();
        return std::unexpected(bytes.error());
    }
    return LoadFromBytes(*bytes, m_file.generic_string());
}

std::expected<void, Error> ScreenScraperShard::LoadFromBytes(std::string_view bytes, std::string_view fileLabel)
{
    m_entries.clear();
    m_byName.clear();
    m_loadedVersion = 0;
    m_discarded = false;
    m_dirty = false;
    m_loadError.reset();
    const std::string label = fileLabel.empty() ? m_file.generic_string() : std::string(fileLabel);

    QtStreamReader reader(bytes);
    const std::uint32_t magic = reader.ReadU32();
    const std::uint32_t version = reader.ReadU32();
    std::string problem;
    if (!reader.Ok())
        problem = "the file is too short to be a ScreenScraper cache";
    else if (magic != Magic)
        problem = std::format("the file is not a ScreenScraper cache (magic 0x{:08X}, expected 0x{:08X})", magic, Magic);
    else if (version > CurrentVersion)
        problem = std::format("the ScreenScraper cache is version {}, this program reads version {}", version, CurrentVersion);
    else if (version < CurrentVersion)
    {
        // Older shards cannot be repaired in place; the old tool drops them and fetches again.
        m_discarded = true;
        m_loadedVersion = version;
        return {};
    }

    std::vector<ScreenScraperGameEntry> entries;
    if (problem.empty())
    {
        const std::uint32_t gameCount = reader.ReadCount(MinimumGameBytes);
        entries.reserve(gameCount);
        for (std::uint32_t i = 0; i < gameCount && reader.Ok(); ++i)
        {
            ScreenScraperGameEntry entry;
            entry.gameName = reader.ReadString();
            entry.gameId = reader.ReadString();
            entry.systemeId = reader.ReadString();
            entry.lastFetched = reader.ReadDateTime();
            entry.found = reader.ReadBool();
            const std::uint32_t mediaCount = reader.ReadCount(MediaEntryBytes);
            entry.medias.reserve(mediaCount);
            for (std::uint32_t j = 0; j < mediaCount && reader.Ok(); ++j)
            {
                ScreenScraperMediaEntry media;
                media.type = reader.ReadString();
                media.parent = reader.ReadString();
                media.region = reader.ReadString();
                media.support = reader.ReadString();
                media.crc = reader.ReadString();
                media.md5 = reader.ReadString();
                media.sha1 = reader.ReadString();
                media.format = reader.ReadString();
                media.fileSize = reader.ReadU64();
                if (reader.Ok())
                    entry.medias.push_back(std::move(media));
            }
            if (reader.Ok())
                entries.push_back(std::move(entry));
        }
        if (reader.Ok() && !reader.AtEnd())
            reader.Fail(std::format("{} unexpected byte(s) after the last entry", reader.Remaining()));
        if (!reader.Ok())
            problem = std::string(reader.Status().error().Message());
    }
    if (!problem.empty())
    {
        Error error(std::format("Cannot read the ScreenScraper cache '{}': {}. It is left untouched and will not be overwritten.", label, problem));
        m_loadError = error;
        return std::unexpected(std::move(error));
    }

    m_entries = std::move(entries);
    for (std::size_t i = 0; i < m_entries.size(); ++i)
        m_byName[m_entries[i].gameName.text] = i;
    m_loadedVersion = version;
    return {};
}

std::string ScreenScraperShard::Serialize() const
{
    QtStreamWriter writer;
    writer.WriteU32(Magic);
    writer.WriteU32(CurrentVersion);
    writer.WriteCount(m_entries.size());
    for (const ScreenScraperGameEntry& entry : m_entries)
    {
        writer.WriteString(entry.gameName);
        writer.WriteString(entry.gameId);
        writer.WriteString(entry.systemeId);
        writer.WriteDateTime(entry.lastFetched);
        writer.WriteBool(entry.found);
        writer.WriteCount(entry.medias.size());
        for (const ScreenScraperMediaEntry& media : entry.medias)
        {
            writer.WriteString(media.type);
            writer.WriteString(media.parent);
            writer.WriteString(media.region);
            writer.WriteString(media.support);
            writer.WriteString(media.crc);
            writer.WriteString(media.md5);
            writer.WriteString(media.sha1);
            writer.WriteString(media.format);
            writer.WriteU64(media.fileSize);
        }
    }
    return writer.TakeBytes();
}

std::expected<void, Error> ScreenScraperShard::Save()
{
    if (m_loadError)
        return std::unexpected(Error(std::format("Refusing to save '{}': it could not be read ({}) and is not overwritten.", m_file.generic_string(),
                                                 m_loadError->Message()),
                                     m_file));
    std::expected<void, Error> written = CacheFileIo::WriteAtomic(m_file, Serialize());
    if (!written)
        return written;
    m_dirty = false;
    return {};
}

const ScreenScraperGameEntry* ScreenScraperShard::Find(std::string_view gameName) const
{
    const auto found = m_byName.find(std::string(gameName));
    return found == m_byName.end() ? nullptr : &m_entries[found->second];
}

bool ScreenScraperShard::IsFresh(std::string_view gameName, int refreshDays, const QtDateTime& now) const
{
    const ScreenScraperGameEntry* entry = Find(gameName);
    if (entry == nullptr || !entry->lastFetched.IsValid())
        return false;
    return entry->lastFetched.DaysTo(now) < refreshDays;
}

void ScreenScraperShard::ReplaceEntry(ScreenScraperGameEntry entry)
{
    const std::string key = entry.gameName.text;
    const auto found = m_byName.find(key);
    if (found != m_byName.end())
        m_entries[found->second] = std::move(entry);
    else
    {
        m_byName[key] = m_entries.size();
        m_entries.push_back(std::move(entry));
    }
    m_dirty = true;
}

} // namespace RetroManager
