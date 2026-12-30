#include "GameLists/SourceGameListSnapshotBuilder.h"

#include <format>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Export/RomArtifacts.h"
#include "Import/ImportSnapshotBuilder.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDItem;
using GenericData::UniqueId;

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

// The game's values with only the media this source holds.
SourceGameListGame MakeGame(const RetroGame& game, const UniqueId& source)
{
    SourceGameListGame item;
    item.values = ImportGameValues::FromGame(game);
    item.makeFavorite = game.MakeFavorite();
    item.makeKidGame = game.MakeKidGame();
    for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
    {
        if (item.values.sourceForMedia[i] != source)
            item.values.media[i].clear();
    }
    item.values.customMedia.clear();
    return item;
}

} // namespace

std::string SourceGameListSnapshotBuilder::WhyNotWritable(const GenericData::GDDocument& document, const UniqueId& source)
{
    for (const ImportSourceInfo& info : ImportSnapshotBuilder::SourcesOf(document))
    {
        if (info.id == source)
            return info.isImage ? std::format("'{}' is a disk image; only a folder source can be written", info.name) : std::string();
    }
    return "the source is not in the project";
}

std::expected<SourceGameListSnapshot, Error> SourceGameListSnapshotBuilder::Build(const GenericData::GDDocument& document, const UniqueId& source)
{
    std::vector<ImportSourceInfo> folders;
    bool found = false;
    for (ImportSourceInfo& info : ImportSnapshotBuilder::SourcesOf(document))
    {
        if (!source.IsNull() && info.id != source)
            continue;
        found = true;
        if (info.isImage)
        {
            if (!source.IsNull())
                return std::unexpected(Error(std::format("'{}' is a disk image; only a folder source can be written", info.name)));
            continue;
        }
        folders.push_back(std::move(info));
    }
    if (!source.IsNull() && !found)
        return std::unexpected(Error("The source is not in the project"));
    if (folders.empty())
        return std::unexpected(Error("The project has no folder source to write a game list to"));

    const GDItem* root = document.Root();
    const GamesData* games = root != nullptr ? FindChild<GamesData>(*root) : nullptr;
    const RetroSystems* systems = games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
    if (systems == nullptr)
        return std::unexpected(Error("The project has no Games container"));

    SourceGameListSnapshot snapshot;
    for (const ImportSourceInfo& info : folders)
    {
        SourceGameListSource item;
        item.id = info.id;
        item.name = info.name;
        item.location = info.location;
        for (const auto& child : systems->Children())
        {
            const auto* system = dynamic_cast<const RetroSystem*>(child.get());
            if (system == nullptr || !system->IsIncluded())
                continue;
            SourceGameListSystem out;
            out.folderName = system->Name();
            for (const auto& gameChild : system->Children())
            {
                const auto* game = dynamic_cast<const RetroGame*>(gameChild.get());
                if (game == nullptr || game->SourceForRomRef().id != info.id)
                    continue;
                if (!game->IsIncluded())
                    ++out.excludedGames;
                else
                    out.games.push_back(MakeGame(*game, info.id));
            }
            if (!out.games.empty())
                item.systems.push_back(std::move(out));
        }
        snapshot.sources.push_back(std::move(item));
    }
    if (snapshot.SystemCount() == 0)
        return std::unexpected(Error("The folder sources hold no game of an included system"));
    return snapshot;
}

} // namespace RetroManager
