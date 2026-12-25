#include "Identify/IdentifySnapshotBuilder.h"

#include <format>
#include <set>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Identify/IdentifyGameKeys.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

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

} // namespace

std::expected<IdentifySnapshot, Error> IdentifySnapshotBuilder::Build(const GDDocument& document, const IdentifyRequest& request, const RetroSystemTable& table)
{
    const GDItem* root = document.Root();
    const GamesData* games = root != nullptr ? FindChild<GamesData>(*root) : nullptr;
    const RetroSystems* systems = games != nullptr ? FindChild<RetroSystems>(*games) : nullptr;
    if (systems == nullptr)
        return std::unexpected(Error("the project has no systems"));
    IdentifySnapshot snapshot;
    snapshot.projectFolder = document.Path().parent_path().string();
    if (const GamesConfig* config = FindChild<GamesConfig>(*games))
    {
        for (const std::string& path : config->DatPaths())
        {
            if (!StringUtil::Trim(path).empty())
                snapshot.datPaths.push_back(std::string(StringUtil::Trim(path)));
        }
        snapshot.libretroPath = std::string(StringUtil::Trim(config->LibretroDatabasePath()));
    }
    const std::set<UniqueId> wanted(request.systems.begin(), request.systems.end());
    std::set<UniqueId> found;
    for (const auto& child : systems->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr || (!wanted.empty() && !wanted.contains(system->Id())))
            continue;
        found.insert(system->Id());
        const std::string folderName = system->System().empty() ? system->Name() : system->System();
        const RetroSystemInfo* info = table.Find(folderName);
        IdentifySystemInfo systemInfo;
        systemInfo.id = system->Id();
        systemInfo.folderName = folderName;
        systemInfo.isArcade = info != nullptr && info->isArcade;
        const std::size_t systemIndex = snapshot.systems.size();
        snapshot.systems.push_back(std::move(systemInfo));
        snapshot.games.reserve(snapshot.games.size() + system->Children().size());
        for (const auto& gameChild : system->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(gameChild.get());
            if (game == nullptr)
                continue;
            IdentifyGameInfo item;
            item.id = game->Id();
            item.system = systemIndex;
            item.name = game->Name();
            item.romPath = game->RomPath();
            item.crc32 = game->Crc32();
            item.md5 = game->Md5();
            item.sha1 = game->Sha1();
            item.identifiedName = game->IdentifiedName();
            item.identifiedBy = game->IdentifiedBy();
            item.dumpStatus = game->DumpStatus();
            for (const auto& [field, origin] : game->MetadataOrigins())
            {
                if (field == "Name")
                    item.nameOrigin = origin;
            }
            snapshot.games.push_back(std::move(item));
        }
    }
    for (const UniqueId& id : wanted)
    {
        if (!found.contains(id))
            return std::unexpected(Error(std::format("system {} is not in the project", id.ToString())));
    }
    return snapshot;
}

IdentifyWanted IdentifySnapshotBuilder::WantedOf(const IdentifySnapshot& snapshot)
{
    IdentifyWanted wanted;
    for (const IdentifyGameInfo& game : snapshot.games)
    {
        IdentifyGameKeys keys = IdentifyGameKeys::Of(game);
        if (snapshot.systems[game.system].isArcade)
        {
            if (!keys.setName.empty())
                wanted.setNames.insert(std::move(keys.setName));
            continue;
        }
        if (!keys.sha1.empty())
            wanted.sha1.insert(std::move(keys.sha1));
        if (!keys.md5.empty())
            wanted.md5.insert(std::move(keys.md5));
        if (!keys.crc32.empty())
            wanted.crc32.insert(std::move(keys.crc32));
    }
    return wanted;
}

} // namespace RetroManager
