#include "Scraper/LaunchBox/LaunchBoxImageIndexBuilder.h"

#include <algorithm>
#include <charconv>
#include <format>

#include "GameNames/LaunchBoxIndexBuilder.h"
#include "Scraper/LaunchBox/LaunchBoxNameKey.h"

namespace RetroManager
{

namespace
{

// The whole text as a number, or false (the old toInt(&ok) accepted nothing else).
bool ParseNumber(const std::string& text, std::int64_t& value)
{
    if (text.empty())
        return false;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    return ec == std::errc() && end == text.data() + text.size();
}

} // namespace

LaunchBoxImageIndexBuilder::LaunchBoxImageIndexBuilder()
{
    m_regionNames.emplace_back();
    m_regionIndex.emplace(std::string(), static_cast<std::uint8_t>(0));
}

bool LaunchBoxImageIndexBuilder::WantsField(std::string_view recordType, std::string_view field) const
{
    if (recordType == "Game")
        return field == "DatabaseID" || field == "Name" || field == "Platform" || field == "Overview" || field == "ReleaseDate" || field == "ReleaseYear" ||
               field == "Developer" || field == "Publisher" || field == "Genres" || field == "MaxPlayers" || field == "CommunityRating" ||
               field == "CommunityRatingCount";
    if (recordType == "GameAlternateName")
        return field == "DatabaseID" || field == "AlternateName";
    if (recordType == "GameImage")
        return field == "DatabaseID" || field == "FileName" || field == "Type" || field == "Region" || field == "CRC32";
    if (recordType == "File")
        return field == "FileName" || field == "Platform" || field == "GameName";
    return false;
}

std::uint16_t LaunchBoxImageIndexBuilder::PlatformIndex(const std::string& platform)
{
    const auto found = m_platformIndex.find(platform);
    if (found != m_platformIndex.end())
        return found->second;
    const auto index = static_cast<std::uint16_t>(m_platforms.size());
    m_platforms.push_back(platform);
    m_platformIndex.emplace(platform, index);
    return index;
}

void LaunchBoxImageIndexBuilder::ClaimKey(std::string key, std::uint8_t priority, std::int32_t id)
{
    const auto [it, inserted] = m_claims.try_emplace(std::move(key), Claim{id, priority});
    // Replaced only by a strictly higher priority: among equals the first record keeps the key.
    if (!inserted && priority > it->second.priority)
        it->second = Claim{id, priority};
}

std::uint8_t LaunchBoxImageIndexBuilder::Intern(std::vector<std::string>& names, std::unordered_map<std::string, std::uint8_t>& index,
                                                const std::string& name, bool& full)
{
    const auto found = index.find(name);
    if (found != index.end())
        return found->second;
    if (names.size() >= 255)
    {
        full = true;
        return 0;
    }
    const auto number = static_cast<std::uint8_t>(names.size());
    names.push_back(name);
    index.emplace(name, number);
    return number;
}

LaunchBoxTextIndex::Ref LaunchBoxImageIndexBuilder::Pool(const std::string& text)
{
    LaunchBoxTextIndex::Ref ref;
    if (text.empty() || m_textPool.size() + text.size() > UINT32_MAX)
        return ref;
    ref.offset = static_cast<std::uint32_t>(m_textPool.size());
    ref.length = static_cast<std::uint32_t>(text.size());
    m_textPool += text;
    return ref;
}

void LaunchBoxImageIndexBuilder::AddText(const LaunchBoxRecord& record, std::int32_t id)
{
    RawText text;
    text.id = id;
    text.name = Pool(record.Field("Name"));
    text.overview = Pool(record.Field("Overview"));
    const std::string& date = record.Field("ReleaseDate");
    text.releaseDate = Pool(date.empty() ? record.Field("ReleaseYear") : date);
    text.developer = Pool(record.Field("Developer"));
    text.publisher = Pool(record.Field("Publisher"));
    text.genres = Pool(record.Field("Genres"));
    std::int64_t number = 0;
    // The rating is a decimal ("4.5"); a text that is not a whole decimal number is none.
    const std::string& rating = record.Field("CommunityRating");
    float value = 0.0f;
    if (!rating.empty())
    {
        const auto [end, ec] = std::from_chars(rating.data(), rating.data() + rating.size(), value);
        if (ec != std::errc() || end != rating.data() + rating.size() || !(value > 0.0f))
            value = 0.0f;
    }
    text.communityRating = value;
    if (ParseNumber(record.Field("CommunityRatingCount"), number) && number > 0 && number <= UINT32_MAX)
        text.communityRatingCount = static_cast<std::uint32_t>(number);
    if (ParseNumber(record.Field("MaxPlayers"), number) && number > 0 && number <= UINT16_MAX)
        text.maxPlayers = static_cast<std::uint16_t>(number);
    m_texts.push_back(text);
}

void LaunchBoxImageIndexBuilder::OnRecord(const LaunchBoxRecord& record)
{
    std::int64_t id = 0;
    if (record.type == "Game")
    {
        const std::string& name = record.Field("Name");
        const std::string& platform = record.Field("Platform");
        if (!ParseNumber(record.Field("DatabaseID"), id) || id <= 0 || id > INT32_MAX || name.empty() || platform.empty())
            return;
        const std::uint16_t platformIndex = PlatformIndex(platform);
        m_platformOfGame[static_cast<std::int32_t>(id)] = platformIndex;
        bool stripped = false;
        const std::string normalised = LaunchBoxNameKey::Normalise(name, &stripped);
        ClaimKey(LaunchBoxNameKey::GameKey(platform, normalised), stripped ? 1 : 3, static_cast<std::int32_t>(id));
        AddText(record, static_cast<std::int32_t>(id));
    }
    else if (record.type == "GameAlternateName")
    {
        const std::string& name = record.Field("AlternateName");
        if (ParseNumber(record.Field("DatabaseID"), id) && id > 0 && id <= INT32_MAX && !name.empty())
            m_aliases.emplace_back(static_cast<std::int32_t>(id), name);
    }
    else if (record.type == "GameImage")
    {
        const std::string& type = record.Field("Type");
        const std::string& fileName = record.Field("FileName");
        if (!ParseNumber(record.Field("DatabaseID"), id) || id <= 0 || id > INT32_MAX || type.empty() || fileName.empty() || fileName.size() > 255)
            return;
        bool full = false;
        RawImage raw;
        raw.databaseId = static_cast<std::int32_t>(id);
        raw.image.type = Intern(m_typeNames, m_typeIndex, type, full);
        raw.image.region = Intern(m_regionNames, m_regionIndex, record.Field("Region"), full);
        if (full)
            return; // more than 255 kinds of type or region: not in any dump; such a record is left out rather than mislabelled
        raw.image.nameOffset = static_cast<std::uint32_t>(m_namePool.size());
        raw.image.nameLength = static_cast<std::uint8_t>(fileName.size());
        m_namePool += fileName;
        std::int64_t crc = 0;
        if (ParseNumber(record.Field("CRC32"), crc) && crc >= 0 && crc <= UINT32_MAX)
        {
            raw.image.crc = static_cast<std::uint32_t>(crc);
            raw.image.flags = LaunchBoxImageIndex::HasCrcFlag;
        }
        m_images.push_back(raw);
    }
    else if (record.type == "File")
    {
        const std::string& file = record.Field("FileName");
        const std::string& game = record.Field("GameName");
        if (record.Field("Platform") == "Arcade" && !file.empty() && !game.empty())
            m_arcadeFiles.emplace_back(LaunchBoxNameKey::Lower(file), game);
    }
}

std::expected<std::shared_ptr<const LaunchBoxImageIndex>, GenericData::Error> LaunchBoxImageIndexBuilder::Finish(const LaunchBoxFiles::Stamp& stamp)
{
    // Alternate names claim after every game has (they need the game's platform); the games came first in the file the old tool read.
    for (auto& [id, name] : m_aliases)
    {
        const auto platform = m_platformOfGame.find(id);
        if (platform == m_platformOfGame.end())
            continue;
        bool stripped = false;
        const std::string normalised = LaunchBoxNameKey::Normalise(name, &stripped);
        if (!normalised.empty())
            ClaimKey(LaunchBoxNameKey::GameKey(m_platforms[platform->second], normalised), stripped ? 0 : 2, id);
    }
    m_aliases.clear();
    m_aliases.shrink_to_fit();

    LaunchBoxImageIndex::Parts parts;
    parts.stamp = stamp;
    for (const auto& [key, claim] : m_claims)
        parts.games.Add(key, claim.id);
    parts.games.Freeze();

    // The ROM names: the key of the game a Files.xml row names, "Arcade|" and its normalised name; a later row of the same ROM replaces an
    // earlier one (as the old hash did).
    std::unordered_map<std::string, std::int32_t> arcade;
    for (const auto& [rom, game] : m_arcadeFiles)
    {
        const auto claim = m_claims.find(LaunchBoxNameKey::GameKey("Arcade", LaunchBoxNameKey::Normalise(game)));
        if (claim != m_claims.end())
            arcade[rom] = claim->second.id;
    }
    for (const auto& [rom, id] : arcade)
        parts.arcade.Add(rom, id);
    parts.arcade.Freeze();
    m_arcadeFiles.clear();
    m_claims.clear();

    // The images, grouped by game; the order inside a game is the order of the file (the old scraper takes "the last one").
    std::stable_sort(m_images.begin(), m_images.end(), [](const RawImage& a, const RawImage& b) { return a.databaseId < b.databaseId; });
    parts.images.reserve(m_images.size());
    parts.groupStart.push_back(0);
    for (std::size_t i = 0; i < m_images.size(); ++i)
    {
        if (parts.groupIds.empty() || parts.groupIds.back() != m_images[i].databaseId)
        {
            if (!parts.groupIds.empty())
                parts.groupStart.push_back(static_cast<std::uint32_t>(parts.images.size()));
            parts.groupIds.push_back(m_images[i].databaseId);
        }
        parts.images.push_back(m_images[i].image);
    }
    parts.groupStart.push_back(static_cast<std::uint32_t>(parts.images.size()));
    if (parts.groupIds.empty())
        parts.groupStart = {0};
    m_images.clear();
    m_images.shrink_to_fit();
    // The text: ascending by id, the first record of an id when the file has several.
    std::stable_sort(m_texts.begin(), m_texts.end(), [](const RawText& a, const RawText& b) { return a.id < b.id; });
    LaunchBoxTextIndex::Parts textParts;
    textParts.records.reserve(m_texts.size());
    for (const RawText& text : m_texts)
        if (textParts.records.empty() || textParts.records.back().id != text.id)
            textParts.records.push_back(text);
    m_texts.clear();
    m_texts.shrink_to_fit();
    textParts.pool = std::move(m_textPool);
    std::expected<std::shared_ptr<const LaunchBoxTextIndex>, GenericData::Error> text = LaunchBoxTextIndex::Create(std::move(textParts));
    if (!text)
        return std::unexpected(text.error());
    parts.text = std::move(*text);
    parts.namePool = std::move(m_namePool);
    parts.typeNames = std::move(m_typeNames);
    parts.regionNames = std::move(m_regionNames);
    return LaunchBoxImageIndex::Create(std::move(parts));
}

std::expected<LaunchBoxImageIndexBuilder::Built, GenericData::Error> LaunchBoxImageIndexBuilder::Build(const std::filesystem::path& folder,
                                                                                                     const std::atomic<bool>* cancel,
                                                                                                     LaunchBoxProgress* progress)
{
    using GenericData::Error;
    const LaunchBoxFiles::Stamp before = LaunchBoxFiles::StampOf(folder);
    if (progress != nullptr)
        progress->Set(LaunchBoxPhase::ReadingData, 0, before.metadataSize + before.filesSize);
    LaunchBoxImageIndexBuilder builder;
    std::expected<std::shared_ptr<const LaunchBoxNameIndex>, Error> names =
        LaunchBoxIndexBuilder::Build(folder, cancel, &builder, progress != nullptr ? &progress->bytesReceived : nullptr);
    if (!names)
        return std::unexpected(names.error());
    if (!(LaunchBoxFiles::StampOf(folder) == before))
        return std::unexpected(Error("the LaunchBox files changed while the index was built"));
    std::expected<std::shared_ptr<const LaunchBoxImageIndex>, Error> images = builder.Finish(before);
    if (!images)
        return std::unexpected(images.error());
    return Built{std::move(*images), std::move(*names)};
}

} // namespace RetroManager
