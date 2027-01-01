#include "Import/ImportSnapshotBuilder.h"

#include <algorithm>
#include <format>
#include <set>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/MetaDataMapEntry.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroImageSource.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDItem;
using GenericData::UniqueId;

namespace
{

template <class T>
T* FindChild(const GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    return nullptr;
}

std::filesystem::path Resolve(const std::string& configured, const std::filesystem::path& projectFolder)
{
    if (configured.empty())
        return {};
    const std::filesystem::path path = std::filesystem::path(std::u8string(configured.begin(), configured.end()));
    if (path.is_absolute() || projectFolder.empty())
        return path.lexically_normal();
    return (projectFolder / path).lexically_normal();
}

ImportSourceInfo MakeSource(const RetroFilesSource& source, const std::filesystem::path& projectFolder)
{
    ImportSourceInfo info;
    info.id = source.Id();
    info.name = source.Name();
    if (const auto* image = dynamic_cast<const RetroImageSource*>(&source))
    {
        info.isImage = true;
        info.configuredPath = image->Filename();
    }
    else if (const auto* folder = dynamic_cast<const RetroFolderSource*>(&source))
    {
        info.configuredPath = folder->FolderPath();
    }
    info.location = Resolve(info.configuredPath, projectFolder);
    info.useInImport = source.UseInImport();
    info.useForRoms = source.UseForRoms();
    info.useForMetaData = source.UseForMetaData();
    info.useForBios = source.UseForBios();
    info.gameListIsComplete = source.GameListIsComplete();
    info.skipEntriesWithoutDescription = source.SkipEntriesWithoutDescription();
    info.neverWriteIntoSource = source.NeverWriteIntoSource();
    info.newGamesNotIncluded = source.NewGamesNotIncluded();
    info.mediaSearchPattern = source.MediaSearchPattern();
    info.mode = source.MetaDataMode();
    for (const auto& child : source.Children())
    {
        if (const auto* entry = dynamic_cast<const MetaDataMapEntry*>(child.get()))
            info.mapEntries.emplace_back(entry->SrcTag(), entry->DstTag());
    }
    return info;
}

ImportSystemSnapshot MakeSystem(const RetroSystem& system, const RetroSystemTable& table, const std::set<UniqueId>* onlyGames)
{
    ImportSystemSnapshot snapshot;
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
    snapshot.games.reserve(system.Children().size());
    for (const auto& child : system.Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        if (game == nullptr)
            continue;
        if (onlyGames != nullptr && !onlyGames->contains(game->Id()))
            continue;
        ImportGameSnapshot item;
        item.id = game->Id();
        item.isIncluded = game->IsIncluded();
        item.values = ImportGameValues::FromGame(*game);
        snapshot.games.push_back(std::move(item));
    }
    return snapshot;
}

} // namespace

std::expected<ImportSnapshot, Error> ImportSnapshotBuilder::Build(const GenericData::GDDocument& document, const ImportRequest& request, const RetroSystemTable& table)
{
    const GDItem* root = document.Root();
    if (root == nullptr)
        return std::unexpected(Error("The project has no content to import into"));
    const GamesData* games = FindChild<GamesData>(*root);
    if (games == nullptr)
        return std::unexpected(Error("The project has no Games container"));
    const GamesConfig* config = FindChild<GamesConfig>(*games);
    const RetroSystems* systems = FindChild<RetroSystems>(*games);
    if (config == nullptr || systems == nullptr)
        return std::unexpected(Error("The project has no Games Config or Systems container"));

    ImportSnapshot snapshot;
    snapshot.kind = request.kind;
    snapshot.options = request.options;
    snapshot.projectFolder = document.Path().parent_path();
    snapshot.onlySelectedGames = request.kind == ImportCommandKind::UpdateMetadata && !request.games.empty();
    snapshot.mameListXml = Resolve(config->MameListXmlPath(), snapshot.projectFolder);
    snapshot.fbneoList = Resolve(config->FbneoListPath(), snapshot.projectFolder);

    if (!request.sourcesOverride.empty())
        snapshot.sources = request.sourcesOverride;
    else
        snapshot.sources = SourcesOf(document);

    std::set<UniqueId> wantedGames(request.games.begin(), request.games.end());
    std::set<UniqueId> wantedSystems(request.systems.begin(), request.systems.end());
    if (snapshot.onlySelectedGames)
    {
        // The systems are those of the selected games.
        wantedSystems.clear();
        for (UniqueId id : request.games)
        {
            const GenericData::GDObject* object = document.Find(id);
            const auto* game = dynamic_cast<const RetroGame*>(object);
            if (game == nullptr)
                return std::unexpected(Error(std::format("The selected game {} is not in the project", id.ToString())));
            if (const auto* system = dynamic_cast<const RetroSystem*>(game->Owner()))
                wantedSystems.insert(system->Id());
        }
    }
    else
    {
        for (UniqueId id : request.systems)
        {
            if (dynamic_cast<const RetroSystem*>(document.Find(id)) == nullptr)
                return std::unexpected(Error(std::format("The system {} is not in the project", id.ToString())));
        }
    }

    for (const auto& child : systems->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        if (!wantedSystems.empty() && !wantedSystems.contains(system->Id()))
            continue;
        snapshot.systems.push_back(MakeSystem(*system, table, snapshot.onlySelectedGames ? &wantedGames : nullptr));
    }
    return snapshot;
}

std::vector<ImportSourceInfo> ImportSnapshotBuilder::SourcesOf(const GenericData::GDDocument& document)
{
    std::vector<ImportSourceInfo> sources;
    const GDItem* root = document.Root();
    const GamesData* games = root != nullptr ? FindChild<GamesData>(*root) : nullptr;
    const GamesConfig* config = games != nullptr ? FindChild<GamesConfig>(*games) : nullptr;
    if (config == nullptr)
        return sources;
    const std::filesystem::path projectFolder = document.Path().parent_path();
    for (const auto& child : config->Children())
    {
        if (const auto* source = dynamic_cast<const RetroFilesSource*>(child.get()))
            sources.push_back(MakeSource(*source, projectFolder));
    }
    return sources;
}

ImportSourceInfo ImportSnapshotBuilder::FolderSource(const std::filesystem::path& folder, std::string name)
{
    ImportSourceInfo info;
    info.name = name.empty() ? folder.filename().string() : std::move(name);
    info.isImage = false;
    info.configuredPath = folder.string();
    info.location = folder;
    info.useInImport = true;
    info.useForRoms = true;
    info.useForMetaData = true;
    return info;
}

} // namespace RetroManager
