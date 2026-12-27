#include "Scraper/Media/MediaNodeEdit.h"

#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "GDAddChildCommand.h"
#include "GDCreateCompleters.h"
#include "GDRegistry.h"
#include "GDSetPropertyCommand.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "Value.h"

namespace RetroManager
{

using namespace GenericData;

bool MediaNodeEdit::SetFrom(GDTransaction& transaction, GDObject& target, const GDObject& scratch, const char* property, std::string& problem)
{
    std::expected<Value, Error> value = scratch.GetProperty(property);
    if (!value)
    {
        problem = std::string(property) + " could not be read: " + value.error().ToString();
        return false;
    }
    auto set = GDSetPropertyCommand::Create(target, property, std::move(*value));
    if (!set)
    {
        problem = std::string(property) + " could not be set: " + set.error().ToString();
        return false;
    }
    transaction.Execute(std::move(*set));
    return true;
}

namespace
{

template <class MediaT>
void CopyFields(MediaT& media, const MediaRecord& record)
{
    media.SetSourceUrl(record.sourceUrl.text);
    media.SetCrc(record.crc.text);
    media.SetRegion(record.region.text);
    media.SetStorageLocation(record.storageLocation.text);
    media.SetFileSize(record.fileSize);
    media.SetSource(record.Source());
}

template <class MediaT>
bool ApplyCommon(GDTransaction& transaction, MediaT& node, const MediaRecord& record, std::string& problem)
{
    bool changed = false;
    auto scratch = GDRegistry::Instance().Create<MediaT>(CreateMode::New);
    CopyFields(*scratch, record);
    if (node.StorageLocation() != record.storageLocation.text)
        changed = MediaNodeEdit::SetFrom(transaction, node, *scratch, "StorageLocation", problem) || changed;
    if (node.Source() != record.Source())
        changed = MediaNodeEdit::SetFrom(transaction, node, *scratch, "Source", problem) || changed;
    if (node.SourceUrl() != record.sourceUrl.text)
        changed = MediaNodeEdit::SetFrom(transaction, node, *scratch, "SourceUrl", problem) || changed;
    if (node.Crc() != record.crc.text)
        changed = MediaNodeEdit::SetFrom(transaction, node, *scratch, "Crc", problem) || changed;
    if (node.Region() != record.region.text)
        changed = MediaNodeEdit::SetFrom(transaction, node, *scratch, "Region", problem) || changed;
    if (node.FileSize() != record.fileSize)
        changed = MediaNodeEdit::SetFrom(transaction, node, *scratch, "FileSize", problem) || changed;
    return changed;
}

} // namespace

bool MediaNodeEdit::Apply(GDTransaction& transaction, ScraperGameMedia& node, const MediaRecord& record, bool lock, std::string& problem)
{
    bool changed = ApplyCommon(transaction, node, record, problem);
    auto scratch = GDRegistry::Instance().Create<ScraperGameMedia>(CreateMode::New);
    if (node.MediaType() != record.MediaType())
    {
        scratch->SetMediaType(record.MediaType());
        changed = SetFrom(transaction, node, *scratch, "MediaType", problem) || changed;
    }
    if (lock && !node.Locked())
    {
        scratch->SetLocked(true);
        changed = SetFrom(transaction, node, *scratch, "Locked", problem) || changed;
    }
    return changed;
}

bool MediaNodeEdit::Apply(GDTransaction& transaction, ScraperSystemMedia& node, const MediaRecord& record, std::string& problem)
{
    bool changed = ApplyCommon(transaction, node, record, problem);
    if (node.MediaType() != record.SystemMediaType())
    {
        auto scratch = GDRegistry::Instance().Create<ScraperSystemMedia>(CreateMode::New);
        scratch->SetMediaType(record.SystemMediaType());
        changed = SetFrom(transaction, node, *scratch, "MediaType", problem) || changed;
    }
    return changed;
}

ScraperGameMedia* MediaNodeEdit::CreateGameNode(GDDocument& document, GDTransaction& transaction, ScraperGame& game, const MediaRecord& record,
                                                const UniqueId& slotId, bool lock, std::string& problem)
{
    auto node = GDRegistry::Instance().Create<ScraperGameMedia>(CreateMode::New);
    node->SetName(game.MakeUniqueChildName(CacheEnumNames::GameMediaType(record.mediaType)));
    node->SetMediaType(record.MediaType());
    if (!slotId.IsNull())
        node->SetConfigRefRef(ObjectRef{slotId, nullptr});
    CopyFields(*node, record);
    node->SetLocked(lock);
    ScraperGameMedia* raw = node.get();
    GDCreateCompleters::Complete(*node, document, game);
    auto command = GDAddChildCommand::Create(game, std::move(node));
    if (!command)
    {
        problem = "a node could not be added: " + command.error().ToString();
        return nullptr;
    }
    transaction.Execute(std::move(*command));
    return raw;
}

ScraperSystemMedia* MediaNodeEdit::CreateSystemNode(GDDocument& document, GDTransaction& transaction, ScraperSystem& system, const MediaRecord& record,
                                                    std::string& problem)
{
    auto node = GDRegistry::Instance().Create<ScraperSystemMedia>(CreateMode::New);
    node->SetName(system.MakeUniqueChildName(CacheEnumNames::SystemMediaType(record.systemMediaType)));
    node->SetMediaType(record.SystemMediaType());
    CopyFields(*node, record);
    ScraperSystemMedia* raw = node.get();
    GDCreateCompleters::Complete(*node, document, system);
    auto command = GDAddChildCommand::Create(system, std::move(node));
    if (!command)
    {
        problem = "a node could not be added: " + command.error().ToString();
        return nullptr;
    }
    transaction.Execute(std::move(*command));
    return raw;
}

} // namespace RetroManager
