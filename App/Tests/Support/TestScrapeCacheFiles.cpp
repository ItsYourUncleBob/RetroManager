#include "Support/TestScrapeCacheFiles.h"

#include <format>

#include "Scraper/Cache/QtStreamWriter.h"

using namespace RetroManager;

namespace RetroManagerTests
{

MediaRecord TestScrapeCacheFiles::GameRecord(std::int32_t platform, const std::string& gameName, std::int32_t mediaType)
{
    MediaRecord record;
    record.platform = platform;
    record.gameName = CacheString(gameName);
    record.mediaType = mediaType;
    record.source = 1;
    record.sourceUrl = CacheString::Null();
    record.crc = CacheString(std::format("{:08x}", platform * 1000 + mediaType));
    record.md5 = CacheString("d41d8cd98f00b204e9800998ecf8427e");
    record.sha1 = CacheString::Null();
    record.region = CacheString("us");
    record.storageLocation = CacheString(std::format("{}/Type{}.png", gameName, mediaType));
    record.fileSize = 12345 + static_cast<std::uint64_t>(mediaType);
    record.imageWidth = 640;
    record.imageHeight = 480;
    return record;
}

MediaRecord TestScrapeCacheFiles::SystemRecord(std::int32_t platform, std::int32_t systemMediaType)
{
    MediaRecord record = GameRecord(platform, "", 0);
    record.gameName = CacheString::Null();
    record.isSystemMedia = true;
    record.systemMediaType = systemMediaType;
    record.storageLocation = CacheString(std::format("_System/Type{}.png", systemMediaType));
    return record;
}

std::vector<MediaRecord> TestScrapeCacheFiles::MixedRecords()
{
    std::vector<MediaRecord> records;
    records.push_back(GameRecord(21, "Example Quest", 5));
    MediaRecord second = GameRecord(21, "Example Quest", 10);
    second.preferredForTypes = {5, 10};
    second.sourceUrl = CacheString("https://images.example.invalid/abc");
    second.source = 2;
    records.push_back(second);
    MediaRecord peeked = GameRecord(17, "Sample Game \xF0\x9F\x8E\xAE Two", 0);
    peeked.isPeekedOnly = true;
    peeked.storageLocation = CacheString::Null();
    peeked.fileSize = 0;
    peeked.md5 = CacheString("");
    records.push_back(peeked);
    records.push_back(SystemRecord(21, 3));
    MediaRecord system = SystemRecord(21, 0);
    system.preferredForSystemTypes = {0};
    system.storageLocation = CacheString("D:/Example/local/logo.png");
    system.source = 3;
    records.push_back(system);
    // A platform, media type and source that nothing knows.
    MediaRecord unknown = GameRecord(9999, "Odd \xC3\xA9 Game", 777);
    unknown.source = 55;
    records.push_back(unknown);
    return records;
}

std::string TestScrapeCacheFiles::OldMediaFile(std::uint32_t version, const std::vector<MediaRecord>& records, const std::vector<bool>& preferred)
{
    QtStreamWriter writer;
    writer.WriteU32(0x524D4358);
    writer.WriteU32(version);
    writer.WriteCount(records.size());
    for (std::size_t i = 0; i < records.size(); ++i)
    {
        const MediaRecord& record = records[i];
        writer.WriteI32(record.platform);
        writer.WriteString(record.gameName);
        writer.WriteI32(record.mediaType);
        writer.WriteI32(record.source);
        writer.WriteString(record.sourceUrl);
        writer.WriteString(record.crc);
        writer.WriteString(record.md5);
        writer.WriteString(record.sha1);
        writer.WriteString(record.region);
        writer.WriteString(record.storageLocation);
        writer.WriteU64(record.fileSize);
        writer.WriteI32(record.imageWidth);
        writer.WriteI32(record.imageHeight);
        writer.WriteBool(i < preferred.size() && preferred[i]);
        if (version >= 2)
        {
            writer.WriteBool(record.isSystemMedia);
            writer.WriteI32(record.systemMediaType);
        }
        if (version >= 3)
            writer.WriteBool(record.isPeekedOnly);
    }
    return writer.TakeBytes();
}

ScreenScraperCacheGame TestScrapeCacheFiles::ShardEntry(const std::string& gameName, bool found, int mediaCount)
{
    ScreenScraperCacheGame entry;
    entry.gameName = CacheString(gameName);
    entry.gameId = found ? CacheString("12345") : CacheString::Null();
    entry.systemeId = found ? CacheString("4") : CacheString::Null();
    entry.lastFetched.julianDay = 2461000;
    entry.lastFetched.milliseconds = 45'000'123;
    entry.lastFetched.spec = QtDateTime::SpecUtc;
    entry.found = found;
    for (int i = 0; i < mediaCount; ++i)
    {
        ScreenScraperCacheMedia media;
        media.type = CacheString(i % 2 == 0 ? "box-2D" : "ss");
        media.parent = CacheString("jeu");
        media.region = i % 3 == 0 ? CacheString::Null() : CacheString("wor");
        media.support = CacheString::Null();
        media.crc = CacheString(std::format("{:08x}", 0xABCD0000u + static_cast<unsigned>(i)));
        media.md5 = CacheString("");
        media.sha1 = CacheString::Null();
        media.format = CacheString("png");
        media.fileSize = 1000u + static_cast<unsigned>(i);
        entry.medias.push_back(media);
    }
    return entry;
}

} // namespace RetroManagerTests
