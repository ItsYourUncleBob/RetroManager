#include "Views/RetroUserEditCompanions.h"

#include "Data/Games/RetroGame.h"
#include "Scraper/Metadata/MetadataUserOrigins.h"

namespace RetroManager
{

void RetroUserEditCompanions::Companions(GenericData::GDObject& object, std::string_view propertyName, const GenericData::Value& newValue,
                                         std::vector<std::unique_ptr<GenericData::GDCommand>>& companions)
{
    (void)newValue;
    auto* game = dynamic_cast<RetroGame*>(&object);
    if (game == nullptr)
        return;
    if (std::unique_ptr<GenericData::GDCommand> command = MetadataUserOrigins::MarkUserCommand(*game, propertyName))
        companions.push_back(std::move(command));
}

} // namespace RetroManager
