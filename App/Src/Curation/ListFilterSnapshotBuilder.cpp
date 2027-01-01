#include "Curation/ListFilterSnapshotBuilder.h"

#include <format>

#include "Data/Games/RetroFilesSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Path.h"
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

std::expected<ListFilterSnapshot, Error> ListFilterSnapshotBuilder::Build(const GDDocument& document, const ListFilterRequest& request, const RetroSystemTable& table)
{
    const auto* system = dynamic_cast<const RetroSystem*>(document.Find(request.system));
    if (system == nullptr)
        return std::unexpected(Error("the system is not in the project"));
    ListFilterSnapshot snapshot;
    snapshot.systemId = system->Id();
    snapshot.systemName = system->Name();
    snapshot.systemFolder = system->System().empty() ? system->Name() : system->System();
    snapshot.maxGamesToKeep = system->MaxGamesToKeep();
    snapshot.listFile = request.listFile;
    if (const RetroSystemInfo* info = table.Find(snapshot.systemFolder))
    {
        snapshot.isArcade = info->isArcade;
        snapshot.platforms = info->launchBoxNames;
    }
    if (const GDItem* root = document.Root())
    {
        if (const auto* project = dynamic_cast<const RetroProject*>(root))
        {
            const std::string cache = std::string(StringUtil::Trim(project->ScrapeCacheRoot()));
            if (!cache.empty())
            {
                std::filesystem::path folder = Path::FromUtf8(cache);
                if (folder.is_relative())
                    folder = document.Path().parent_path() / folder;
                snapshot.launchBoxFolder = folder / "LaunchBox";
            }
        }
        if (const auto* scraper = FindChild<ScraperData>(*root))
        {
            if (const auto* config = FindChild<ScraperConfig>(*scraper))
                snapshot.regionPriority = config->RegionPriority();
        }
    }
    snapshot.games.reserve(system->Children().size());
    for (const auto& child : system->Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        if (game == nullptr)
            continue;
        // Extra games (hacks, homebrew) are the user's to pick: they are no candidates and are not changed.
        const auto* source = dynamic_cast<const RetroFilesSource*>(document.Find(game->SourceForRomRef().id));
        if (source != nullptr && source->NewGamesNotIncluded())
        {
            ++snapshot.leftAlone;
            continue;
        }
        ListFilterGameInfo info;
        info.id = game->Id();
        info.name = game->Name();
        info.romPath = game->RomPath();
        info.identifiedName = game->IdentifiedName();
        info.region = game->Region();
        info.isIncluded = game->IsIncluded();
        info.ourRanking = game->OurRanking();
        snapshot.games.push_back(std::move(info));
    }
    return snapshot;
}

} // namespace RetroManager
