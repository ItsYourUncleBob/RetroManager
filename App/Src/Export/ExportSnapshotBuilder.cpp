#include "Export/ExportSnapshotBuilder.h"

#include <format>

#include "Data/Destinations/Destination.h"
#include "Data/Destinations/Destinations.h"
#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Export/ExportPublishList.h"
#include "Export/RomArtifacts.h"
#include "Imaging/MixPlanBuilder.h"
#include "Import/ImportSnapshotBuilder.h"
#include "Path.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/ScrapedSlotResolver.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDItem;

namespace
{

template <class T>
const T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (const T* found = dynamic_cast<const T*>(child.get()))
            return found;
    }
    return nullptr;
}

// A list file of the Games Config, resolved against the project folder; empty when the setting is.
std::filesystem::path ListPath(const std::string& setting, const std::filesystem::path& projectFolder)
{
    if (setting.empty())
        return {};
    std::filesystem::path list = GenericData::Path::FromUtf8(setting);
    if (list.is_relative() && !projectFolder.empty())
        list = projectFolder / list;
    return list.lexically_normal();
}

ExportSystemSnapshot MakeSystem(const RetroSystem& system, const RetroSystemTable& table)
{
    ExportSystemSnapshot snapshot;
    snapshot.id = system.Id();
    snapshot.folderName = system.Name();
    const std::string tableId = system.System().empty() ? system.Name() : system.System();
    snapshot.tableId = tableId;
    if (const RetroSystemInfo* known = table.Find(tableId))
    {
        snapshot.info = *known;
        snapshot.isKnownSystem = true;
    }
    snapshot.info.id = snapshot.folderName;
    for (const auto& child : system.Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        if (game == nullptr || !game->IsIncluded())
            continue;
        ExportGameSnapshot item;
        item.id = game->Id();
        item.values = ImportGameValues::FromGame(*game);
        item.makeFavorite = game->MakeFavorite();
        item.makeKidGame = game->MakeKidGame();
        snapshot.games.push_back(std::move(item));
    }
    return snapshot;
}

} // namespace

std::expected<ExportSnapshot, Error> ExportSnapshotBuilder::Build(const GenericData::GDDocument& document, const ExportRequest& request, const RetroSystemTable& table)
{
    const GDItem* root = document.Root();
    if (root == nullptr)
        return std::unexpected(Error("The project has no content to export"));
    const Destinations* destinations = FindChild<Destinations>(*root);
    if (destinations == nullptr)
        return std::unexpected(Error("The project has no Destinations container"));
    const Destination* destination = dynamic_cast<const Destination*>(document.Find(request.destination));
    if (destination == nullptr)
        return std::unexpected(Error(std::format("The destination {} is not in the project", request.destination.ToString())));
    const GamesData* games = FindChild<GamesData>(*root);
    const RetroSystems* systems = games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
    if (systems == nullptr)
        return std::unexpected(Error("The project has no Games container"));

    ExportSnapshot snapshot;
    snapshot.mode = request.mode;
    snapshot.projectFolder = document.Path().parent_path();
    snapshot.destination.id = destination->Id();
    snapshot.destination.name = destination->Name();
    snapshot.destination.kind = destination->Kind();
    snapshot.destination.exportRoms = destination->ExportRoms();
    snapshot.destination.exportBios = destination->ExportBios();
    snapshot.destination.exportMedia = destination->ExportMedia();
    snapshot.destination.keepDeviceState = destination->KeepDeviceState();
    if (destination->RootPath().empty())
        return std::unexpected(Error(std::format("The destination '{}' has no folder set", destination->Name())));
    std::filesystem::path path = GenericData::Path::FromUtf8(destination->RootPath());
    if (path.is_relative() && !snapshot.projectFolder.empty())
        path = snapshot.projectFolder / path;
    snapshot.destination.root = path.lexically_normal();
    snapshot.sources = ImportSnapshotBuilder::SourcesOf(document);
    if (const GamesConfig* config = FindChild<GamesConfig>(*games))
    {
        snapshot.mameListXml = ListPath(config->MameListXmlPath(), snapshot.projectFolder);
        snapshot.fbneoList = ListPath(config->FbneoListPath(), snapshot.projectFolder);
    }

    // Slot files are looked at once each (a cached check); the resolver is the Media tab's, so what a slot shows is what it publishes.
    MediaFileCheck files(true);
    ScrapedSlotResolver resolver(document, &files);
    MixPlanBuilder plans(document, &files);
    for (const auto& child : systems->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        for (const auto& gameChild : system->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(gameChild.get());
            if (game == nullptr || (system->IsIncluded() && game->IsIncluded()))
                continue;
            std::string romPath = RomArtifacts::CleanGameListPath(game->RomPath());
            if (!romPath.empty())
                snapshot.notExported.push_back({system->Name(), game->Name(), std::move(romPath)});
        }
        if (!system->IsIncluded())
            continue;
        ExportSystemSnapshot item = MakeSystem(*system, table);
        if (item.games.empty())
            continue;
        if (snapshot.destination.exportMedia)
            ExportPublishList::Fill(*system, item, resolver, plans, snapshot.problems);
        snapshot.systems.push_back(std::move(item));
    }
    return snapshot;
}

} // namespace RetroManager
