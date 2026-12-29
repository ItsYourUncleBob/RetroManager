#include "Scraper/Metadata/MetadataText.h"

namespace RetroManager
{

const std::optional<std::string>& MetadataText::Text(MetadataField field) const
{
    static const std::optional<std::string> none;
    switch (field)
    {
    case MetadataField::Name: return name;
    case MetadataField::Description: return description;
    case MetadataField::ReleaseDate: return releaseDate;
    case MetadataField::Developer: return developer;
    case MetadataField::Publisher: return publisher;
    case MetadataField::Genre: return genre;
    case MetadataField::Players: return players;
    case MetadataField::Family: return family;
    case MetadataField::Rating: return none;
    }
    return none;
}

bool MetadataText::Has(MetadataField field) const
{
    return field == MetadataField::Rating ? rating.has_value() : Text(field).has_value();
}

bool MetadataText::IsEmpty() const
{
    for (const MetadataField field : MetadataFields::All())
        if (Has(field))
            return false;
    return true;
}

void MetadataText::Take(const MetadataText& other, MetadataField field)
{
    switch (field)
    {
    case MetadataField::Name: name = other.name; break;
    case MetadataField::Description: description = other.description; break;
    case MetadataField::Rating: rating = other.rating; break;
    case MetadataField::ReleaseDate: releaseDate = other.releaseDate; break;
    case MetadataField::Developer: developer = other.developer; break;
    case MetadataField::Publisher: publisher = other.publisher; break;
    case MetadataField::Genre: genre = other.genre; break;
    case MetadataField::Players: players = other.players; break;
    case MetadataField::Family: family = other.family; break;
    }
}

} // namespace RetroManager
