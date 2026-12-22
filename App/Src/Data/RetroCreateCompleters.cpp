#include "Data/RetroCreateCompleters.h"

#include <expected>
#include <memory>
#include <string_view>

#include "GDCreateCompleters.h"
#include "GDObject.h"
#include "GDRegistry.h"
#include "Log.h"

namespace RetroManager
{

using namespace GenericData;

GDItem* RetroCreateCompleters::AddNew(GDItem& parent, const char* className)
{
    std::expected<std::unique_ptr<GDItem>, Error> created = GDRegistry::Instance().CreateItem(className, CreateMode::New);
    if (!created)
    {
        Log::Error() << created.error();
        return nullptr;
    }
    GDItem* raw = created->get();
    std::expected<GDItem*, Error> added = parent.AddChild(std::move(*created));
    if (!added)
    {
        Log::Error() << added.error();
        return nullptr;
    }
    AddFixedChildren(*raw);
    return raw;
}

void RetroCreateCompleters::AddFixedChildren(GDItem& item)
{
    const std::string_view name = item.Class().Name();
    if (name == "RetroProject")
    {
        AddNew(item, "GamesData");
        AddNew(item, "ScraperData");
        AddNew(item, "Destinations");
    }
    else if (name == "GamesData")
    {
        AddNew(item, "GamesConfig");
        AddNew(item, "RetroSystems");
    }
    else if (name == "ScraperData")
    {
        AddNew(item, "ScraperConfig");
        AddNew(item, "ScrapedData");
        AddNew(item, "MixData");
    }
    else if (name == "MixData")
    {
        AddNew(item, "MixMediaSources");
    }
}

void RetroCreateCompleters::Complete(GDObject& created, GDDocument&, GDItem&)
{
    if (GDItem* item = dynamic_cast<GDItem*>(&created))
        AddFixedChildren(*item);
}

bool RetroCreateCompleters::Register()
{
    GDCreateCompleters::Register("GamesData", &RetroCreateCompleters::Complete);
    GDCreateCompleters::Register("ScraperData", &RetroCreateCompleters::Complete);
    GDCreateCompleters::Register("MixData", &RetroCreateCompleters::Complete);
    return true;
}

} // namespace RetroManager
