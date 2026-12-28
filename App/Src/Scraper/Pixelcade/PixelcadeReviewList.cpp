#include "Scraper/Pixelcade/PixelcadeReviewList.h"

#include <chrono>
#include <format>
#include <unordered_map>
#include <unordered_set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Path.h"
#include "Scraper/Pixelcade/PixelcadeMatcher.h"
#include "Scraper/Scrape/ScrapeSlotCatalog.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::GDItem;
using GenericData::UniqueId;

namespace
{

std::string FileNameOf(const std::string& romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    return slash == std::string::npos ? romPath : romPath.substr(slash + 1);
}

// The first level of the slot's chain (the slot, then its game media fallbacks) that asks Pixelcade; null when none does.
const GameMediaSourceConfig* PixelcadeLevel(const GameMediaSourceConfig& slot)
{
    if (slot.Source() == ImageSource::PixelcadeOnly)
        return &slot;
    for (const auto& child : slot.Children())
        if (const auto* level = dynamic_cast<const GameMediaSourceConfig*>(child.get()); level != nullptr && level->Source() == ImageSource::PixelcadeOnly)
            return level;
    return nullptr;
}

std::string LocationOf(const std::filesystem::path& file)
{
    return std::filesystem::absolute(file).lexically_normal().generic_string();
}

} // namespace

std::expected<PixelcadeReviewReport, Error> PixelcadeReviewList::Build(const GenericData::GDDocument& document, const RetroSystemTable& table,
                                                                      const ScrapeScopeRequest& request)
{
    const auto started = std::chrono::steady_clock::now();
    const GDItem* root = document.Root();
    const auto* project = dynamic_cast<const RetroProject*>(root);
    if (project == nullptr)
        return std::unexpected(Error("The document is not a RetroManager project"));
    const GDItem* systems = ScrapedNodes::SystemsOf(*root);
    const ScrapedData* scraped = ScrapedNodes::ScrapedDataOf(*root);
    const ScraperConfig* config = nullptr;
    for (const auto& child : root->Children())
        if (const auto* scraper = dynamic_cast<const ScraperData*>(child.get()))
            for (const auto& item : scraper->Children())
                if (const auto* found = dynamic_cast<const ScraperConfig*>(item.get()))
                    config = found;
    if (systems == nullptr || scraped == nullptr || config == nullptr)
        return std::unexpected(Error("The project has no scraper configuration or scraped data"));

    PixelcadeReviewReport report;
    std::vector<std::string> ids;
    for (const RetroSystemInfo& info : table.Systems())
        ids.push_back(info.pixelcadeId);
    const PixelcadeIndex index = PixelcadeIndex::Scan(PixelcadeIndex::ResolveFolder(config->PixelcadeMarqueesPath(), document.Path().parent_path()),
                                                      PixelcadeIndex::HyphenatedIds(ids));
    report.state = index.GetState();
    report.stateText = index.StateText();
    if (!index.Ready())
        return report;

    const std::vector<const ScraperSystemConfig*> configs = ScrapeSlotCatalog::Configs(*config);
    std::unordered_map<UniqueId, const ScraperGame*> scrapedGames;
    for (const auto& child : scraped->Children())
        if (const auto* scrapedSystem = dynamic_cast<const ScraperSystem*>(child.get()))
            for (const auto& gameChild : scrapedSystem->Children())
                if (const auto* scrapedGame = dynamic_cast<const ScraperGame*>(gameChild.get()))
                    scrapedGames[scrapedGame->GameRef().id] = scrapedGame;

    const std::unordered_set<UniqueId> wantedGames(request.gameIds.begin(), request.gameIds.end());
    bool foundSystem = request.systemId.empty() || request.scope != ScrapeScope::System;
    for (const auto& child : systems->Children())
    {
        const auto* system = dynamic_cast<const RetroSystem*>(child.get());
        if (system == nullptr)
            continue;
        const std::string tableId = system->System().empty() ? system->Name() : system->System();
        switch (request.scope)
        {
        case ScrapeScope::Project:
        case ScrapeScope::SystemImages:
            if (!system->IsEffectivelyIncluded())
                continue;
            break;
        case ScrapeScope::System:
            if (tableId != request.systemId && system->Name() != request.systemId)
                continue;
            foundSystem = true;
            break;
        case ScrapeScope::Games:
            break;
        }
        const RetroSystemInfo* info = table.Find(tableId);
        if (info == nullptr || info->pixelcadeId.empty())
            continue;
        // The slots whose chain asks Pixelcade.
        struct PixelcadeSlot
        {
            const GameMediaSourceConfig* slot = nullptr;
            const GameMediaSourceConfig* level = nullptr;
        };
        std::vector<PixelcadeSlot> slots;
        for (const ScrapeSlotCatalog::GameSlot& slot : ScrapeSlotCatalog::For(configs, tableId).gameSlots)
            if (const GameMediaSourceConfig* level = PixelcadeLevel(*slot.config))
                slots.push_back({slot.config, level});
        if (slots.empty())
            continue;

        for (const auto& gameChild : system->Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(gameChild.get());
            if (game == nullptr)
                continue;
            if (request.scope == ScrapeScope::Games ? !wantedGames.contains(game->Id()) : !game->IsEffectivelyIncluded())
                continue;
            const ScraperGame* scrapedGame = nullptr;
            if (const auto found = scrapedGames.find(game->Id()); found != scrapedGames.end())
                scrapedGame = found->second;
            const PixelcadeMatch match = PixelcadeMatcher::Match(index, info->pixelcadeId, FileNameOf(game->RomPath()), game->Name());
            for (const PixelcadeSlot& entry : slots)
            {
                const ScraperGameMedia* own = nullptr;
                if (scrapedGame != nullptr)
                    for (const auto& mediaChild : scrapedGame->Children())
                        if (const auto* media = dynamic_cast<const ScraperGameMedia*>(mediaChild.get()); media != nullptr && media->ConfigRefRef().id == entry.slot->Id())
                        {
                            own = media;
                            break;
                        }
                if (own != nullptr && own->Locked())
                {
                    ++report.locked;
                    continue;
                }
                ++report.slotsLooked;
                switch (match.kind)
                {
                case PixelcadeMatch::Kind::None: ++report.noMatch; continue;
                case PixelcadeMatch::Kind::Confident: ++report.confident; continue;
                case PixelcadeMatch::Kind::Questionable: ++report.questionable; break;
                }
                if (own != nullptr && own->Source() == MediaSource::Pixelcade && own->StorageLocation() == LocationOf(match.file))
                    continue;
                PixelcadeReviewEntry review;
                review.systemId = tableId;
                review.gameId = game->Id();
                review.gameName = game->Name();
                review.slotId = entry.slot->Id();
                review.slotName = entry.slot->Name();
                review.mediaType = entry.level->MediaType();
                review.file = match.file;
                review.fileName = match.fileName;
                review.score = match.score;
                report.entries.push_back(std::move(review));
            }
        }
    }
    if (request.scope == ScrapeScope::System && !foundSystem)
        return std::unexpected(Error(std::format("The system '{}' is not in the project", request.systemId)));
    report.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return report;
}

} // namespace RetroManager
