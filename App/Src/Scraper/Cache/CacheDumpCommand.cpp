#include "Scraper/Cache/CacheDumpCommand.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <ostream>

#include "Scraper/Cache/CacheEnumNames.h"
#include "Scraper/Cache/CacheFileIo.h"
#include "Scraper/Cache/CachePlatforms.h"
#include "Scraper/Cache/MediaCacheStore.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Cache/ScreenScraperCacheStore.h"
#include "Scraper/Cache/ScreenScraperShard.h"
#include "StringUtil.h"

namespace RetroManager
{

namespace fs = std::filesystem;
using GenericData::StringUtil;

namespace
{

constexpr int ExitOk = 0;
constexpr int ExitDifferent = 1;
constexpr int ExitUsage = 2;

struct DumpOptions
{
    std::string command = "summary";
    std::string system;
    std::string game;
    std::size_t limit = SIZE_MAX;
};

// A cell of a tab-separated line: tabs and line breaks become spaces.
std::string Cell(const CacheString& value)
{
    std::string text = value.text;
    for (char& c : text)
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    return text;
}

bool ContainsIgnoreCase(const std::string& haystackLower, const std::string& needleLower)
{
    return needleLower.empty() || haystackLower.find(needleLower) != std::string::npos;
}

std::string MagicText(std::uint32_t magic)
{
    std::string text;
    for (int shift = 24; shift >= 0; shift -= 8)
        text += static_cast<char>((magic >> shift) & 0xFF);
    return text;
}

std::uint32_t Be32(const std::string& bytes, std::size_t offset)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value = (value << 8) | (offset + i < bytes.size() ? static_cast<unsigned char>(bytes[offset + i]) : 0);
    return value;
}

std::optional<std::size_t> ParseCount(const std::string& text)
{
    std::size_t value = 0;
    const auto [end, code] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (code != std::errc() || end != text.data() + text.size())
        return std::nullopt;
    return value;
}

// Parses everything after the root. Returns false (after printing the usage problem) on an error.
bool ParseOptions(std::span<const std::string> arguments, DumpOptions& options, std::ostream& err)
{
    std::size_t i = 0;
    if (i < arguments.size() && !arguments[i].starts_with("--"))
        options.command = arguments[i++];
    const bool known = options.command == "summary" || options.command == "media" || options.command == "screenscraper" || options.command == "verify";
    if (!known)
    {
        err << "Unknown command '" << options.command << "'.\n";
        return false;
    }
    if (options.command == "screenscraper")
    {
        if (i >= arguments.size() || arguments[i].starts_with("--"))
        {
            err << "screenscraper needs a system id.\n";
            return false;
        }
        options.system = arguments[i++];
    }
    for (; i < arguments.size(); ++i)
    {
        const std::string& name = arguments[i];
        const bool takesValue = name == "--game" || name == "--limit" || (name == "--system" && options.command == "media");
        if (!takesValue)
        {
            err << "Unknown or misplaced argument '" << name << "'.\n";
            return false;
        }
        if (i + 1 >= arguments.size())
        {
            err << name << " needs a value.\n";
            return false;
        }
        const std::string& value = arguments[++i];
        if (name == "--game")
            options.game = value;
        else if (name == "--system")
            options.system = value;
        else if (const std::optional<std::size_t> count = ParseCount(value))
            options.limit = *count;
        else
        {
            err << "--limit needs a number, not '" << value << "'.\n";
            return false;
        }
    }
    if (options.command == "summary" || options.command == "verify")
        if (!options.game.empty() || options.limit != SIZE_MAX)
        {
            err << options.command << " takes no options.\n";
            return false;
        }
    return true;
}

template <class Map>
void PrintCounts(std::ostream& out, const char* title, const Map& counts)
{
    out << "  " << title << ":";
    bool first = true;
    for (const auto& [name, count] : counts)
    {
        out << (first ? " " : ", ") << name << " " << count;
        first = false;
    }
    if (first)
        out << " none";
    out << '\n';
}

std::string SizeAndVersion(const std::string& bytes)
{
    return std::format("magic {}  version {}  {} bytes", MagicText(Be32(bytes, 0)), Be32(bytes, 4), bytes.size());
}

// Returns true when the file was read.
bool SummariseMedia(const fs::path& root, const RetroSystemTable* table, std::ostream& out)
{
    const fs::path path = ScrapeCachePaths::MediaCacheFile(root);
    std::error_code code;
    if (!fs::exists(path, code))
    {
        out << "MediaCache.dat  (none)\n";
        return true;
    }
    std::expected<std::string, GenericData::Error> bytes = CacheFileIo::ReadAll(path);
    if (!bytes)
    {
        out << "MediaCache.dat  ERROR: " << bytes.error().Message() << '\n';
        return false;
    }
    MediaCacheStore store(root);
    if (std::expected<void, GenericData::Error> loaded = store.LoadFromBytes(*bytes); !loaded)
    {
        out << "MediaCache.dat  " << SizeAndVersion(*bytes) << "  ERROR: " << loaded.error().Message() << '\n';
        return false;
    }
    std::map<std::string, std::size_t> byPlatform;
    std::map<std::string, std::size_t> byType;
    std::map<std::string, std::size_t> bySystemType;
    std::map<std::string, std::size_t> bySource;
    std::size_t peeked = 0;
    std::size_t system = 0;
    std::size_t absolute = 0;
    std::size_t preferred = 0;
    for (const auto& [id, record] : store.Records())
    {
        ++byPlatform[CachePlatforms::Label(table, record.platform)];
        ++bySource[CacheEnumNames::Source(record.source)];
        if (record.isSystemMedia)
        {
            ++system;
            ++bySystemType[CacheEnumNames::SystemMediaType(record.systemMediaType)];
        }
        else
            ++byType[CacheEnumNames::GameMediaType(record.mediaType)];
        peeked += record.isPeekedOnly ? 1 : 0;
        absolute += ScrapeCachePaths::IsAbsoluteLocation(record.storageLocation.text) ? 1 : 0;
        preferred += record.IsPreferredAny() ? 1 : 0;
    }
    out << "MediaCache.dat  " << SizeAndVersion(*bytes) << "  records " << store.Size() << '\n';
    out << "  peeked-only " << peeked << ", system media " << system << ", absolute storage location " << absolute << ", preferred " << preferred
        << '\n';
    PrintCounts(out, "by platform", byPlatform);
    PrintCounts(out, "by game media type", byType);
    PrintCounts(out, "by system media type", bySystemType);
    PrintCounts(out, "by source", bySource);
    return true;
}

bool SummariseShard(const fs::path& root, const std::string& systemId, std::ostream& out)
{
    const fs::path path = ScrapeCachePaths::ScreenScraperFile(root, systemId);
    const std::string name = "ScreenScraperCache/" + systemId + ".dat";
    std::expected<std::string, GenericData::Error> bytes = CacheFileIo::ReadAll(path);
    if (!bytes)
    {
        out << name << "  ERROR: " << bytes.error().Message() << '\n';
        return false;
    }
    ScreenScraperShard shard(path);
    if (std::expected<void, GenericData::Error> loaded = shard.LoadFromBytes(*bytes); !loaded)
    {
        out << name << "  " << SizeAndVersion(*bytes) << "  ERROR: " << loaded.error().Message() << '\n';
        return false;
    }
    if (shard.WasDiscarded())
    {
        out << name << "  " << SizeAndVersion(*bytes) << "  older version, dropped on load by the old tool\n";
        return true;
    }
    std::size_t found = 0;
    std::size_t medias = 0;
    std::size_t withoutSysteme = 0;
    std::size_t invalidDates = 0;
    for (const ScreenScraperGameEntry& entry : shard.Entries())
    {
        found += entry.found ? 1 : 0;
        medias += entry.medias.size();
        withoutSysteme += entry.systemeId.text.empty() ? 1 : 0;
        invalidDates += entry.lastFetched.IsValid() ? 0 : 1;
    }
    out << name << "  " << SizeAndVersion(*bytes) << "  games " << shard.Size() << "  found " << found << "  not found " << shard.Size() - found
        << "  media entries " << medias << "  without systeme id " << withoutSysteme << "  invalid date " << invalidDates << '\n';
    return true;
}

int RunSummary(const fs::path& root, const RetroSystemTable* table, std::ostream& out)
{
    bool allRead = SummariseMedia(root, table, out);
    const ScreenScraperCacheStore store(root);
    for (const std::string& id : store.SystemIdsOnDisk())
        allRead = SummariseShard(root, id, out) && allRead;
    return allRead ? ExitOk : ExitDifferent;
}

int RunMedia(const fs::path& root, const RetroSystemTable* table, const DumpOptions& options, std::ostream& out, std::ostream& err)
{
    MediaCacheStore store(root);
    if (std::expected<void, GenericData::Error> loaded = store.Load(); !loaded)
    {
        err << loaded.error().Message() << '\n';
        return ExitDifferent;
    }
    const std::string needle = StringUtil::ToLowerAscii(options.game);
    std::size_t printed = 0;
    for (const auto& [id, record] : store.Records())
    {
        if (printed >= options.limit)
            break;
        const std::string system = CachePlatforms::Label(table, record.platform);
        if (!options.system.empty() && system != options.system)
            continue;
        if (!ContainsIgnoreCase(StringUtil::ToLowerAscii(record.gameName.text), needle))
            continue;
        const std::string flags = std::string(record.isPeekedOnly ? "P" : "") + (record.IsPreferredAny() ? "F" : "");
        out << system << '\t' << Cell(record.gameName) << '\t' << (record.isSystemMedia ? "system" : "game") << '\t'
            << (record.isSystemMedia ? CacheEnumNames::SystemMediaType(record.systemMediaType) : CacheEnumNames::GameMediaType(record.mediaType))
            << '\t' << CacheEnumNames::Source(record.source) << '\t' << Cell(record.region) << '\t' << record.imageWidth << '\t'
            << record.imageHeight << '\t' << record.fileSize << '\t' << flags << '\t' << Cell(record.crc) << '\t' << Cell(record.sourceUrl) << '\t'
            << Cell(record.storageLocation) << '\n';
        ++printed;
    }
    return ExitOk;
}

int RunScreenScraper(const fs::path& root, const DumpOptions& options, std::ostream& out, std::ostream& err)
{
    ScreenScraperShard shard(ScrapeCachePaths::ScreenScraperFile(root, options.system));
    if (std::expected<void, GenericData::Error> loaded = shard.Load(); !loaded)
    {
        err << loaded.error().Message() << '\n';
        return ExitDifferent;
    }
    if (shard.WasDiscarded())
        err << "Note: the file has an older version (" << shard.LoadedVersion() << ") and is dropped by the old tool.\n";
    const std::string needle = StringUtil::ToLowerAscii(options.game);
    std::size_t printed = 0;
    for (const ScreenScraperGameEntry& entry : shard.Entries())
    {
        if (printed >= options.limit)
            break;
        if (!ContainsIgnoreCase(StringUtil::ToLowerAscii(entry.gameName.text), needle))
            continue;
        out << options.system << '\t' << Cell(entry.gameName) << '\t' << Cell(entry.gameId) << '\t' << Cell(entry.systemeId) << '\t'
            << entry.lastFetched.ToString() << '\t' << (entry.found ? "found" : "not found") << '\t' << entry.medias.size() << '\n';
        ++printed;
    }
    return ExitOk;
}

// "identical", or the first differing offset.
std::string Compare(const std::string& original, const std::string& rewritten)
{
    const std::size_t common = std::min(original.size(), rewritten.size());
    for (std::size_t i = 0; i < common; ++i)
        if (original[i] != rewritten[i])
            return std::format("DIFFERENT: first differing byte at offset {} (file {} bytes, rewritten {} bytes)", i, original.size(), rewritten.size());
    if (original.size() != rewritten.size())
        return std::format("DIFFERENT: one is a prefix of the other, first differing offset {} (file {} bytes, rewritten {} bytes)", common,
                           original.size(), rewritten.size());
    return {};
}

bool VerifyMedia(const fs::path& root, std::ostream& out)
{
    const fs::path path = ScrapeCachePaths::MediaCacheFile(root);
    std::error_code code;
    if (!fs::exists(path, code))
    {
        out << "MediaCache.dat: (none)\n";
        return true;
    }
    std::expected<std::string, GenericData::Error> bytes = CacheFileIo::ReadAll(path);
    if (!bytes)
    {
        out << "MediaCache.dat: UNREADABLE: " << bytes.error().Message() << '\n';
        return false;
    }
    MediaCacheStore store(root);
    if (std::expected<void, GenericData::Error> loaded = store.LoadFromBytes(*bytes); !loaded)
    {
        out << "MediaCache.dat: UNREADABLE: " << loaded.error().Message() << '\n';
        return false;
    }
    const std::string difference = Compare(*bytes, store.Serialize());
    if (!difference.empty())
    {
        out << "MediaCache.dat: " << difference << (store.LoadedVersion() < MediaCacheStore::CurrentVersion ? " (an older version is upgraded on save)" : "")
            << '\n';
        return false;
    }
    out << "MediaCache.dat: identical (" << store.Size() << " records, " << bytes->size() << " bytes)\n";
    return true;
}

bool VerifyShard(const fs::path& root, const std::string& systemId, std::ostream& out)
{
    const fs::path path = ScrapeCachePaths::ScreenScraperFile(root, systemId);
    const std::string name = "ScreenScraperCache/" + systemId + ".dat";
    std::expected<std::string, GenericData::Error> bytes = CacheFileIo::ReadAll(path);
    if (!bytes)
    {
        out << name << ": UNREADABLE: " << bytes.error().Message() << '\n';
        return false;
    }
    ScreenScraperShard shard(path);
    if (std::expected<void, GenericData::Error> loaded = shard.LoadFromBytes(*bytes); !loaded)
    {
        out << name << ": UNREADABLE: " << loaded.error().Message() << '\n';
        return false;
    }
    if (shard.WasDiscarded())
    {
        out << name << ": skipped, version " << shard.LoadedVersion() << " is dropped on load by the old tool (nothing to compare)\n";
        return true;
    }
    const std::string difference = Compare(*bytes, shard.Serialize());
    if (!difference.empty())
    {
        out << name << ": " << difference << '\n';
        return false;
    }
    out << name << ": identical (" << shard.Size() << " games, " << bytes->size() << " bytes)\n";
    return true;
}

int RunVerify(const fs::path& root, std::ostream& out)
{
    bool allIdentical = VerifyMedia(root, out);
    const ScreenScraperCacheStore store(root);
    for (const std::string& id : store.SystemIdsOnDisk())
        allIdentical = VerifyShard(root, id, out) && allIdentical;
    out << (allIdentical ? "All files identical.\n" : "Some files differ or cannot be read.\n");
    return allIdentical ? ExitOk : ExitDifferent;
}

void PrintUsage(std::ostream& err)
{
    err << "Usage: CacheDump <cacheRoot> [summary | media [--system id] [--game text] [--limit n] |\n"
           "                              screenscraper <system> [--game text] [--limit n] | verify]\n"
           "Exit codes: 0 done, 1 a file differs or cannot be read, 2 usage.\n";
}

} // namespace

int CacheDumpCommand::Run(std::span<const std::string> arguments, const RetroSystemTable* table, std::ostream& out, std::ostream& err)
{
    if (arguments.empty() || arguments[0].starts_with("--"))
    {
        PrintUsage(err);
        return ExitUsage;
    }
    DumpOptions options;
    if (!ParseOptions(arguments.subspan(1), options, err))
    {
        PrintUsage(err);
        return ExitUsage;
    }
    const fs::path root = fs::path(StringUtil::ToWide(arguments[0]));
    std::error_code code;
    if (!fs::is_directory(root, code))
    {
        err << "The cache folder '" << arguments[0] << "' does not exist.\n";
        return ExitDifferent;
    }
    if (options.command == "media")
        return RunMedia(root, table, options, out, err);
    if (options.command == "screenscraper")
        return RunScreenScraper(root, options, out, err);
    if (options.command == "verify")
        return RunVerify(root, out);
    return RunSummary(root, table, out);
}

} // namespace RetroManager
