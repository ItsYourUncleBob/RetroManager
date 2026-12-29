#include "Scraper/Metadata/MetadataGameState.h"

#include "Data/Games/RetroGame.h"

namespace RetroManager
{

MetadataGameState MetadataGameState::Read(const RetroGame& game)
{
    MetadataGameState state;
    state.gameId = game.Id();
    state.name = game.Name();
    state.description = game.Description();
    state.rating = game.Rating();
    state.releaseDate = game.ReleaseDate();
    state.developer = game.Developer();
    state.publisher = game.Publisher();
    state.genre = game.Genre();
    state.players = game.Players();
    state.family = game.Family();
    for (const auto& [field, origin] : game.MetadataOrigins())
        for (const MetadataField known : MetadataFields::All())
            if (field == MetadataFields::PropertyName(known))
                state.origins[MetadataFields::Index(known)] = origin;
    return state;
}

bool MetadataGameState::IsUser(MetadataField field) const
{
    const auto& origin = origins[MetadataFields::Index(field)];
    return origin.has_value() && *origin == MetadataOrigin::User;
}

const std::string& MetadataGameState::Text(MetadataField field) const
{
    static const std::string none;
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

} // namespace RetroManager
