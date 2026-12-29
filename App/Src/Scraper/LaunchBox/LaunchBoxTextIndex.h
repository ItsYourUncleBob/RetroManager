#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"

namespace RetroManager
{

// The text LaunchBox has for its games, from Metadata.xml (decision D28): one record per DatabaseID of a game (its name and whatever of the rest it has), ids ascending, with the texts in
// one pool. It is section 6 of the index file (Docs/Design/LaunchBox.md) and is read only when somebody asks (LaunchBoxImageIndex::Text): the
// image part of the index neither loads nor holds it. The texts are as the data file has them (XML entities decoded by the reader), not cleaned.
// Read-only after it exists, so any number of threads may use it.
class LaunchBoxTextIndex
{
public:
    // Where a text is in the pool.
    struct Ref
    {
        std::uint32_t offset = 0;
        std::uint32_t length = 0;
    };
    // One game's record (the layout of the file).
    struct Record
    {
        std::int32_t id = 0;
        // The game's <Name>.
        Ref name;
        Ref overview;
        // <ReleaseDate> as written ("1991-06-23T00:00:00-07:00"), else <ReleaseYear> ("1991"), else empty.
        Ref releaseDate;
        Ref developer;
        Ref publisher;
        // <Genres> as written ("Action;Platform").
        Ref genres;
        // <CommunityRating> as written (0 to 5); 0 when absent or not a number.
        float communityRating = 0.0f;
        std::uint32_t communityRatingCount = 0;
        // <MaxPlayers>; 0 when absent or not a number.
        std::uint16_t maxPlayers = 0;
        std::uint16_t reserved = 0;
    };
    static_assert(sizeof(Record) == 64);

    struct Parts
    {
        // Ascending by id, one per id.
        std::vector<Record> records;
        std::string pool;
    };

    // The texts of one game, as views into the index.
    struct Entry
    {
        std::int32_t id = 0;
        std::string_view name;
        std::string_view overview;
        std::string_view releaseDate;
        std::string_view developer;
        std::string_view publisher;
        std::string_view genres;
        float communityRating = 0.0f;
        std::uint32_t communityRatingCount = 0;
        int maxPlayers = 0;
    };

    // Checks the parts (ids ascending, every text inside the pool) and makes an index of them.
    [[nodiscard]] static std::expected<std::shared_ptr<const LaunchBoxTextIndex>, GenericData::Error> Create(Parts parts);

    // The record of the game, or false when LaunchBox has no text for it.
    [[nodiscard]] bool Find(std::int32_t databaseId, Entry& entry) const;

    [[nodiscard]] std::size_t Size() const { return m_parts.records.size(); }
    [[nodiscard]] const Parts& GetParts() const { return m_parts; }

private:
    explicit LaunchBoxTextIndex(Parts parts) : m_parts(std::move(parts)) {}

    Parts m_parts;
};

} // namespace RetroManager
