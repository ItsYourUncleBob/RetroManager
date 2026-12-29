#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Error.h"
#include "GameNames/LaunchBoxNameIndex.h"
#include "GameNames/LaunchBoxRecordSink.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndex.h"
#include "Scraper/LaunchBox/LaunchBoxProgress.h"

namespace RetroManager
{

// Builds the LaunchBoxImageIndex, with the text of the games (LaunchBoxTextIndex), from the records of Metadata.xml (Game, GameAlternateName, GameImage) and Files.xml (File), with the key
// rules of the old scraper: a key is claimed by the highest of four priorities (a game's own name 3, an alternate name 2, a game's name with
// its trailing "(...)" removed 1, an alternate name so reduced 0), and by the first record among equals. It is a sink of the record reader;
// Build runs it in the same pass as the name index of the list filter.
class LaunchBoxImageIndexBuilder final : public LaunchBoxRecordSink
{
public:
    // Both indexes, from one pass.
    struct Built
    {
        std::shared_ptr<const LaunchBoxImageIndex> images;
        std::shared_ptr<const LaunchBoxNameIndex> names;
    };

    // Reads Metadata.xml (required) and Files.xml (when present) of the folder. The name index is the one of LaunchBoxIndexBuilder. An Error
    // when Metadata.xml cannot be read, is damaged, or the build is cancelled (`cancel` may be null), or when the files changed during the
    // build. `progress` (optional) follows the bytes read.
    [[nodiscard]] static std::expected<Built, GenericData::Error> Build(const std::filesystem::path& folder, const std::atomic<bool>* cancel,
                                                                        LaunchBoxProgress* progress = nullptr);

    LaunchBoxImageIndexBuilder();

    bool WantsField(std::string_view recordType, std::string_view field) const override;
    void OnRecord(const LaunchBoxRecord& record) override;

    // After the last record: makes the index (the builder is spent afterwards).
    [[nodiscard]] std::expected<std::shared_ptr<const LaunchBoxImageIndex>, GenericData::Error> Finish(const LaunchBoxFiles::Stamp& stamp);

private:
    struct Claim
    {
        std::int32_t id = 0;
        std::uint8_t priority = 0;
    };
    // An image before the records are grouped by game.
    struct RawImage
    {
        std::int32_t databaseId = 0;
        LaunchBoxImageIndex::Image image;
    };

    // A game's text before the records are sorted by id: the same layout as the index, the texts already in the pool.
    using RawText = LaunchBoxTextIndex::Record;

    LaunchBoxTextIndex::Ref Pool(const std::string& text);
    void AddText(const LaunchBoxRecord& record, std::int32_t id);
    void ClaimKey(std::string key, std::uint8_t priority, std::int32_t id);
    std::uint8_t Intern(std::vector<std::string>& names, std::unordered_map<std::string, std::uint8_t>& index, const std::string& name, bool& full);
    std::uint16_t PlatformIndex(const std::string& platform);

    std::unordered_map<std::string, Claim> m_claims;
    std::vector<std::string> m_platforms;
    std::unordered_map<std::string, std::uint16_t> m_platformIndex;
    std::unordered_map<std::int32_t, std::uint16_t> m_platformOfGame;
    std::vector<std::pair<std::int32_t, std::string>> m_aliases;
    std::vector<std::pair<std::string, std::string>> m_arcadeFiles;
    std::vector<RawImage> m_images;
    std::vector<RawText> m_texts;
    std::string m_textPool;
    std::string m_namePool;
    std::vector<std::string> m_typeNames;
    std::unordered_map<std::string, std::uint8_t> m_typeIndex;
    // Region 0 is "no region".
    std::vector<std::string> m_regionNames;
    std::unordered_map<std::string, std::uint8_t> m_regionIndex;
};

} // namespace RetroManager
