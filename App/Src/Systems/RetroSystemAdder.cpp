#include "Systems/RetroSystemAdder.h"

#include <exception>
#include <memory>
#include <set>
#include <utility>

#include "GDAddChildCommand.h"
#include "GDCommandStack.h"
#include "GDCreateCompleters.h"
#include "GDDocument.h"
#include "GDItem.h"
#include "GDRegistry.h"
#include "GDTransaction.h"
#include "Log.h"
#include "Systems/RetroSystemLabels.h"
#include "Value.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// The ids the container already has: the System property of each RetroSystem child, else its name.
std::set<std::string> PresentIds(const GDItem& container)
{
    std::set<std::string> present;
    for (const std::unique_ptr<GDItem>& child : container.Children())
    {
        std::string id;
        const std::expected<Value, Error> value = child->GetProperty("System");
        if (value)
        {
            if (const std::string* text = value->TryAs<std::string>())
                id = *text;
        }
        present.insert(id.empty() ? child->Name() : id);
    }
    return present;
}

const GDItem* FindContainerIn(const GDItem& item)
{
    if (item.Class().Name() == "RetroSystems")
        return &item;
    for (const std::unique_ptr<GDItem>& child : item.Children())
    {
        if (const GDItem* found = FindContainerIn(*child))
            return found;
    }
    return nullptr;
}

} // namespace

GDItem* RetroSystemAdder::FindContainer(GDDocument& document)
{
    const GDItem* root = document.Root();
    return root != nullptr ? const_cast<GDItem*>(FindContainerIn(*root)) : nullptr;
}

std::vector<const RetroSystemInfo*> RetroSystemAdder::MissingSystems(const RetroSystemTable& table, const GDItem& container)
{
    const std::set<std::string> present = PresentIds(container);
    std::vector<const RetroSystemInfo*> missing;
    for (const RetroSystemInfo* info : RetroSystemLabels::SortedByCategory(table))
    {
        if (!present.contains(info->id))
            missing.push_back(info);
    }
    return missing;
}

std::expected<std::size_t, Error> RetroSystemAdder::Add(GDCommandStack& stack, GDItem& container, const RetroSystemTable& table,
                                                         const std::vector<std::string>& ids)
{
    GDDocument* document = container.Document();
    if (document == nullptr)
        return std::unexpected(Error("The Systems item is not in a project"));

    // Everything is checked and built first, so that a refusal changes nothing.
    const std::set<std::string> present = PresentIds(container);
    std::set<std::string> seen;
    std::vector<std::unique_ptr<GDAddChildCommand>> commands;
    for (const std::string& id : ids)
    {
        if (table.Find(id) == nullptr)
            return std::unexpected(Error("'" + id + "' is not a system of the system table"));
        if (present.contains(id) || !seen.insert(id).second)
            continue;
        std::expected<std::unique_ptr<GDItem>, Error> created = GDRegistry::Instance().CreateItem("RetroSystem", CreateMode::New);
        if (!created)
            return std::unexpected(created.error());
        std::unique_ptr<GDItem> item = std::move(*created);
        item->SetName(id);
        if (std::expected<void, Error> set = item->SetProperty("System", Value::From(std::string(id))); !set)
            return std::unexpected(set.error());
        if (std::expected<void, Error> set = item->SetProperty("IsIncluded", Value::From(true)); !set)
            return std::unexpected(set.error());
        GDCreateCompleters::Complete(*item, *document, container);
        std::expected<std::unique_ptr<GDAddChildCommand>, Error> command = GDAddChildCommand::Create(container, std::move(item));
        if (!command)
            return std::unexpected(command.error());
        commands.push_back(std::move(*command));
    }
    if (commands.empty())
        return std::size_t{0};

    const std::size_t count = commands.size();
    try
    {
        GDTransaction transaction(stack, count == 1 ? "Add System" : "Add " + std::to_string(count) + " Systems");
        for (std::unique_ptr<GDAddChildCommand>& command : commands)
            transaction.Execute(std::move(command));
        transaction.Commit();
    }
    catch (const std::exception& exception)
    {
        return std::unexpected(Error(std::string("Adding the systems failed: ") + exception.what()));
    }
    return count;
}

} // namespace RetroManager
