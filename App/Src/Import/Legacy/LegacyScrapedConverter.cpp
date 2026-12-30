#include "Import/Legacy/LegacyScrapedConverter.h"

#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"
#include "Import/Legacy/LegacyGamesConverter.h"
#include "Import/Legacy/LegacyTree.h"
#include "Scraper/Cache/CacheEnumNames.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

void CopyMedia(ScraperMedia& target, const LegacyScrapedMedia& old)
{
    target.SetSourceUrl(old.sourceUrl);
    target.SetCrc(old.crc);
    target.SetRegion(old.region);
    target.SetStorageLocation(old.storageLocation);
    target.SetFileSize(old.fileSize);
    target.SetSource(static_cast<MediaSource>(old.source));
}

} // namespace

RetroGame* LegacyScrapedConverter::Match(LegacyContext::SystemState& state, const std::string& romPath, bool& byCase)
{
    byCase = false;
    const std::string key = LegacyGamesConverter::RomKey(romPath);
    if (const auto exact = state.byPath.find(key); exact != state.byPath.end())
        return exact->second;
    if (!state.lowerBuilt)
    {
        state.lowerBuilt = true;
        state.byLowerPath.reserve(state.byPath.size());
        for (const auto& [path, game] : state.byPath)
            state.byLowerPath[StringUtil::ToLowerAscii(path)].push_back(game);
    }
    const auto found = state.byLowerPath.find(StringUtil::ToLowerAscii(key));
    if (found == state.byLowerPath.end() || found->second.size() != 1)
        return nullptr;
    byCase = true;
    return found->second.front();
}

void LegacyScrapedConverter::ConvertSystem(LegacyContext& context, const LegacyScrapedSystem& old)
{
    LegacyReport& report = context.report;
    const RetroSystemInfo* info = old.platformNumber ? context.table.FindByCacheId(*old.platformNumber) : nullptr;
    const std::string label = old.platformText.empty() ? std::string("(no platform)") : old.platformText;
    if (info == nullptr)
    {
        report.Skipped("RetroScraperSystem", "the system table has no such system", label);
        if (!old.games.empty())
            report.Skipped("RetroScraperGame", "its system is not in the system table", label, old.games.size());
        return;
    }
    const auto stateIt = context.systemStates.find(info->id);
    if (stateIt == context.systemStates.end() || stateIt->second.system == nullptr)
    {
        report.Skipped("RetroScraperSystem", "the game project has no such system", info->id);
        if (!old.games.empty())
            report.Skipped("RetroScraperGame", "its system is not in the game project", info->id, old.games.size());
        return;
    }
    LegacyContext::SystemState& state = stateIt->second;
    if (state.scraperSystem == nullptr)
    {
        auto* node = LegacyTree::Make<ScraperSystem>(*context.scrapedData, info->id, info->id, report, "RetroScraperSystem");
        if (node == nullptr)
        {
            report.Skipped("RetroScraperGame", "its system could not be added", info->id, old.games.size());
            return;
        }
        node->SetSystemRef(ObjectRef{state.system->Id(), nullptr});
        state.scraperSystem = node;
    }
    ScraperSystem& scraperSystem = *state.scraperSystem;
    report.Converted("RetroScraperSystem");

    for (const LegacyScrapedMedia& media : old.systemMedia)
    {
        if (!media.mediaTypeValid)
        {
            report.Skipped("RetroScraperSystemMedia", "its media type is not one the new project knows", info->id);
            continue;
        }
        auto* node = LegacyTree::Make<ScraperSystemMedia>(scraperSystem, CacheEnumNames::SystemMediaType(media.mediaType), "System Media", report,
                                                         "RetroScraperSystemMedia");
        if (node == nullptr)
            continue;
        node->SetMediaType(static_cast<SystemImageMediaType>(media.mediaType));
        CopyMedia(*node, media);
        report.Converted("RetroScraperSystemMedia");
    }

    for (const LegacyScrapedGame& oldGame : old.games)
    {
        bool byCase = false;
        RetroGame* game = Match(state, oldGame.romPath, byCase);
        if (game == nullptr)
        {
            report.Skipped("RetroScraperGame", "no game of the system has the same ROM path", info->id + ": " + oldGame.romPath);
            if (!oldGame.media.empty())
                report.Skipped("RetroScraperGameMedia", "its scraper game has no game", {}, oldGame.media.size());
            continue;
        }
        if (byCase)
            report.NotCarried("RetroScraperGame.RomPath", "matched to the game whose ROM path differs only in letter case", info->id + ": " + oldGame.romPath);
        auto* node = LegacyTree::Make<ScraperGame>(scraperSystem, oldGame.gameName.empty() ? game->Name() : oldGame.gameName, "Game", report,
                                                  "RetroScraperGame");
        if (node == nullptr)
        {
            if (!oldGame.media.empty())
                report.Skipped("RetroScraperGameMedia", "its scraper game could not be added", {}, oldGame.media.size());
            continue;
        }
        node->SetGameRef(ObjectRef{game->Id(), nullptr});
        node->SetScreenScraperGameId(oldGame.screenScraperGameId);
        node->SetCacheName(oldGame.gameName);
        // Hashes of the scraper game fill what the game lacks.
        if (game->Crc32().empty() && !oldGame.crc32.empty())
            game->SetCrc32(oldGame.crc32);
        if (game->Md5().empty() && !oldGame.md5.empty())
            game->SetMd5(oldGame.md5);
        if (oldGame.hadProcessedTags)
            report.NotCarried("RetroScraperGame.ProcessedImageTags", "shader processing is not ported", oldGame.gameName);
        report.Converted("RetroScraperGame");
        for (const LegacyScrapedMedia& media : oldGame.media)
        {
            if (!media.mediaTypeValid)
            {
                report.Skipped("RetroScraperGameMedia", "its media type is not one the new project knows", oldGame.gameName);
                continue;
            }
            auto* mediaNode = LegacyTree::Make<ScraperGameMedia>(*node, CacheEnumNames::GameMediaType(media.mediaType), "Media", report,
                                                                "RetroScraperGameMedia");
            if (mediaNode == nullptr)
                continue;
            mediaNode->SetMediaType(static_cast<GameImageMediaType>(media.mediaType));
            CopyMedia(*mediaNode, media);
            mediaNode->SetLocked(media.locked);
            mediaNode->SetHasAlternatives(media.hasAlternatives);
            if (media.configRef != 0)
            {
                const auto config = context.configIds.find(media.configRef);
                if (config != context.configIds.end())
                    mediaNode->SetConfigRefRef(ObjectRef{config->second, nullptr});
                else
                    report.NotCarried("RetroScraperGameMedia.ConfigRef", "its media slot is not in the new project", oldGame.gameName);
            }
            report.Converted("RetroScraperGameMedia");
        }
    }
}

} // namespace RetroManager
