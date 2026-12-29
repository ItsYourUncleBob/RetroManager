#pragma once

#include <array>
#include <string_view>

namespace RetroManager
{

// The text fields of a RetroGame that Scrape Metadata can fill. The names are the game's property names (and the keys of MetadataOrigins).
// Appended only: nothing stores the numbers, but the report and the tests list the fields in this order.
enum class MetadataField
{
    Name,
    Description,
    Rating,
    ReleaseDate,
    Developer,
    Publisher,
    Genre,
    Players,
    Family
};

class MetadataFields
{
public:
    MetadataFields() = delete;

    static constexpr std::size_t Count = 9;

    // Every field, in the order of the enum.
    [[nodiscard]] static constexpr std::array<MetadataField, Count> All()
    {
        return {MetadataField::Name,      MetadataField::Description, MetadataField::Rating,  MetadataField::ReleaseDate, MetadataField::Developer,
                MetadataField::Publisher, MetadataField::Genre,       MetadataField::Players, MetadataField::Family};
    }
    // The property of RetroGame ("ReleaseDate"), and the key of its origin.
    [[nodiscard]] static constexpr std::string_view PropertyName(MetadataField field)
    {
        switch (field)
        {
        case MetadataField::Name: return "Name";
        case MetadataField::Description: return "Description";
        case MetadataField::Rating: return "Rating";
        case MetadataField::ReleaseDate: return "ReleaseDate";
        case MetadataField::Developer: return "Developer";
        case MetadataField::Publisher: return "Publisher";
        case MetadataField::Genre: return "Genre";
        case MetadataField::Players: return "Players";
        case MetadataField::Family: return "Family";
        }
        return {};
    }
    [[nodiscard]] static constexpr std::size_t Index(MetadataField field) { return static_cast<std::size_t>(field); }
};

} // namespace RetroManager
