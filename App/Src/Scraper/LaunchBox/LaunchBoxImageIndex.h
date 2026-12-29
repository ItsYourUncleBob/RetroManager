#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"
#include "Error.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Scraper/LaunchBox/LaunchBoxKeyTable.h"
#include "Scraper/LaunchBox/LaunchBoxTextIndex.h"

namespace RetroManager
{

// What the scraper needs of the LaunchBox dump, as flat arrays that load from one file with a few reads:
// - the game table: "platform|normalised name" (LaunchBoxNameKey) -> DatabaseID, a game's own name before its alternate names;
// - the arcade table: lower-case ROM file name (from Files.xml) -> DatabaseID;
// - the image records of every DatabaseID: type, region, file name, CRC-32, in the order of Metadata.xml (the old scraper picks "the last one").
// Built by LaunchBoxImageIndexBuilder in the same pass over Metadata.xml that builds the name index of the list filter; saved to its own
// versioned file (Docs/Design/LaunchBox.md has the layout). The file also holds the text of the games (decision D28, LaunchBoxTextIndex), which this
// object does not load or keep: Text() reads it from the file when somebody asks. Read-only after it exists (the lazy text load is guarded), so any
// number of threads may use it at once.
class LaunchBoxImageIndex
{
public:
    // One image record, 12 bytes (the layout of the file).
    struct Image
    {
        // Where the file name is in the name pool, and how long it is.
        std::uint32_t nameOffset = 0;
        std::uint32_t crc = 0;
        std::uint8_t nameLength = 0;
        // Index into the type names and the region names (region 0 is "no region").
        std::uint8_t type = 0;
        std::uint8_t region = 0;
        std::uint8_t flags = 0;
    };
    static_assert(sizeof(Image) == 12);
    static constexpr std::uint8_t HasCrcFlag = 1;

    // The parts an index is made of: what the builder fills and the file holds.
    struct Parts
    {
        LaunchBoxKeyTable games;
        LaunchBoxKeyTable arcade;
        std::vector<std::string> typeNames;
        // Entry 0 must be the empty text.
        std::vector<std::string> regionNames;
        // The DatabaseIDs that have images, ascending, and where the images of each start in `images` (one more entry: the end).
        std::vector<std::int32_t> groupIds;
        std::vector<std::uint32_t> groupStart;
        std::vector<Image> images;
        std::string namePool;
        LaunchBoxFiles::Stamp stamp;
        // The text of the games: given by the builder (kept until ReleaseText), or null.
        std::shared_ptr<const LaunchBoxTextIndex> text;
        // Where the text section of the file is, for a loaded index (Load fills them): the file, the offset of the section's payload, its length.
        std::filesystem::path textFile;
        std::uint64_t textOffset = 0;
        std::uint64_t textLength = 0;
    };

    // The file format version; a file of another version is not read (the index is built again from the data).
    static constexpr std::uint32_t FormatVersion = 2;

    // Checks the parts (every offset, type and region in range, ids ascending) and makes an index of them.
    [[nodiscard]] static std::expected<std::shared_ptr<const LaunchBoxImageIndex>, GenericData::Error> Create(Parts parts);

    // --- lookups ---
    // The id of the game of a platform by its normalised name (LaunchBoxNameKey::Normalise), or 0.
    [[nodiscard]] std::int32_t FindGame(std::string_view platform, std::string_view normalisedName) const;
    // The id of the arcade game of a ROM file name (lower case, no extension), or 0.
    [[nodiscard]] std::int32_t FindArcadeRom(std::string_view lowerRomName) const { return m_parts.arcade.Find(lowerRomName); }
    // The images of a game in file order; empty when it has none.
    [[nodiscard]] std::span<const Image> ImagesOf(std::int32_t databaseId) const;
    [[nodiscard]] std::string_view FileName(const Image& image) const { return std::string_view(m_parts.namePool).substr(image.nameOffset, image.nameLength); }
    [[nodiscard]] std::string_view TypeName(const Image& image) const { return m_parts.typeNames[image.type]; }
    [[nodiscard]] std::string_view RegionName(const Image& image) const { return m_parts.regionNames[image.region]; }
    // The number of a type text, or -1 when no image has it.
    [[nodiscard]] int FindType(std::string_view typeName) const;
    // LaunchBoxRegions::Matches for the record, from a table made when the index was made.
    [[nodiscard]] bool RegionMatches(const Image& image, RegionEnum region) const;

    // --- sizes ---
    [[nodiscard]] std::size_t GameKeyCount() const { return m_parts.games.Size(); }
    [[nodiscard]] std::size_t ArcadeRomCount() const { return m_parts.arcade.Size(); }
    [[nodiscard]] std::size_t ImageCount() const { return m_parts.images.size(); }
    [[nodiscard]] std::size_t GamesWithImagesCount() const { return m_parts.groupIds.size(); }
    [[nodiscard]] const std::vector<std::string>& TypeNames() const { return m_parts.typeNames; }
    [[nodiscard]] const std::vector<std::string>& RegionNames() const { return m_parts.regionNames; }
    // The size and time of the data files this index was made from.
    [[nodiscard]] const LaunchBoxFiles::Stamp& Stamp() const { return m_parts.stamp; }

    // --- text ---
    // The text of the games: the part the builder handed over, else read from the text section of the file (a loaded index, or after ReleaseText),
    // and held only as long as the caller holds the result (a second call while it is held shares it). Null, with `problem` (when given) set, when
    // the file cannot be read, was replaced by another build, or is damaged. An index made without a file and without text has an empty one.
    [[nodiscard]] std::shared_ptr<const LaunchBoxTextIndex> Text(std::string* problem = nullptr) const;
    // After Save: forgets the text held in memory and finds it in `file` from now on (the index of a session that built it does not keep it).
    // False when the file has no text section (then the text stays in memory).
    bool ReleaseText(const std::filesystem::path& file) const;

    // --- file ---
    // Writes the index to `file` (through "<file>.part", renamed when complete).
    [[nodiscard]] std::expected<void, GenericData::Error> Save(const std::filesystem::path& file) const;
    // Reads an index file. An Error when it cannot be read, is of another version, is damaged, or (`expected` given) was made from other data.
    [[nodiscard]] static std::expected<std::shared_ptr<const LaunchBoxImageIndex>, GenericData::Error> Load(const std::filesystem::path& file,
                                                                                                          const LaunchBoxFiles::Stamp* expected);

private:
    explicit LaunchBoxImageIndex(Parts parts);

    Parts m_parts;
    mutable std::mutex m_textMutex;
    mutable std::shared_ptr<const LaunchBoxTextIndex> m_text;
    mutable std::weak_ptr<const LaunchBoxTextIndex> m_loadedText;
    mutable std::filesystem::path m_textFile;
    mutable std::uint64_t m_textOffset = 0;
    mutable std::uint64_t m_textLength = 0;
    // Per region name, a bit for each RegionEnum it satisfies.
    std::vector<std::uint8_t> m_regionMasks;
};

} // namespace RetroManager
