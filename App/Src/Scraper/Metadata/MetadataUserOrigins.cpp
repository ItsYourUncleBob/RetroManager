#include "Scraper/Metadata/MetadataUserOrigins.h"

#include <format>
#include <utility>

#include "Data/Games/RetroGame.h"
#include "GDRegistry.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Scraper/Metadata/MetadataField.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The command that sets MetadataOrigins of the game to `origins`, through a scratch game that holds the list and gives it as a Value.
std::unique_ptr<GDCommand> SetOrigins(RetroGame& game, const std::vector<std::pair<std::string, MetadataOrigin>>& origins)
{
    const std::unique_ptr<RetroGame> scratch = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
    scratch->MetadataOriginsMutable().assign(origins.begin(), origins.end());
    std::expected<Value, Error> value = scratch->GetProperty("MetadataOrigins");
    if (!value)
        return nullptr;
    auto command = GDSetPropertyCommand::Create(game, "MetadataOrigins", std::move(*value));
    if (!command)
        return nullptr;
    return std::move(*command);
}

} // namespace

bool MetadataUserOrigins::IsTextField(std::string_view property)
{
    for (const MetadataField field : MetadataFields::All())
        if (MetadataFields::PropertyName(field) == property)
            return true;
    return false;
}

bool MetadataUserOrigins::IsUser(const RetroGame& game, std::string_view property)
{
    for (const auto& [field, origin] : game.MetadataOrigins())
        if (field == property)
            return origin == MetadataOrigin::User;
    return false;
}

std::size_t MetadataUserOrigins::UserFieldCount(const RetroGame& game)
{
    std::size_t count = 0;
    for (const auto& [field, origin] : game.MetadataOrigins())
        if (origin == MetadataOrigin::User && IsTextField(field))
            ++count;
    return count;
}

std::unique_ptr<GDCommand> MetadataUserOrigins::MarkUserCommand(RetroGame& game, std::string_view property)
{
    if (!IsTextField(property) || IsUser(game, property))
        return nullptr;
    std::vector<std::pair<std::string, MetadataOrigin>> origins(game.MetadataOrigins().begin(), game.MetadataOrigins().end());
    bool found = false;
    for (auto& [field, origin] : origins)
    {
        if (field == property)
        {
            origin = MetadataOrigin::User;
            found = true;
        }
    }
    if (!found)
        origins.emplace_back(std::string(property), MetadataOrigin::User);
    return SetOrigins(game, origins);
}

std::unique_ptr<GDCommand> MetadataUserOrigins::ForgetCommand(RetroGame& game)
{
    if (UserFieldCount(game) == 0)
        return nullptr;
    std::vector<std::pair<std::string, MetadataOrigin>> origins;
    for (const auto& [field, origin] : game.MetadataOrigins())
        if (!(origin == MetadataOrigin::User && IsTextField(field)))
            origins.emplace_back(field, origin);
    return SetOrigins(game, origins);
}

MetadataUserOrigins::ForgetResult MetadataUserOrigins::Forget(GDCommandStack& stack, const std::vector<RetroGame*>& games)
{
    ForgetResult result;
    std::vector<std::unique_ptr<GDCommand>> commands;
    for (RetroGame* game : games)
    {
        const std::size_t fields = UserFieldCount(*game);
        if (fields == 0)
            continue;
        std::unique_ptr<GDCommand> command = ForgetCommand(*game);
        if (command == nullptr)
            continue;
        commands.push_back(std::move(command));
        ++result.games;
        result.fields += fields;
    }
    if (commands.empty())
        return result;
    GDTransaction transaction(stack, std::format("Forget User Edits: {} field(s) of {} game(s)", result.fields, result.games));
    for (std::unique_ptr<GDCommand>& command : commands)
        transaction.Execute(std::move(command));
    transaction.Commit();
    return result;
}

} // namespace RetroManager
