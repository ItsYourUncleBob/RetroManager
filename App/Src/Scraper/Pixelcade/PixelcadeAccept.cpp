#include "Scraper/Pixelcade/PixelcadeAccept.h"

#include <fstream>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDRegistry.h"
#include "GDTransaction.h"
#include "Scraper/Cache/MediaRecord.h"
#include "Scraper/Media/MediaNodeEdit.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ImageSizeProbe.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using namespace GenericData;

std::expected<PixelcadeAcceptResult, Error> PixelcadeAccept::Accept(GDDocument& document, GDCommandStack& stack, const PixelcadeReviewEntry& entry)
{
    const auto* game = dynamic_cast<const RetroGame*>(document.Find(entry.gameId));
    if (game == nullptr)
        return std::unexpected(Error("The game '" + entry.gameName + "' is no longer in the project"));
    const auto* retroSystem = dynamic_cast<const RetroSystem*>(game->Owner());
    if (retroSystem == nullptr)
        return std::unexpected(Error("The game '" + entry.gameName + "' is not in a system"));
    const auto* slot = dynamic_cast<const GameMediaSourceConfig*>(document.Find(entry.slotId));
    if (slot == nullptr)
        return std::unexpected(Error("The slot '" + entry.slotName + "' is no longer in the configuration"));

    std::error_code ec;
    if (entry.file.empty() || !std::filesystem::is_regular_file(entry.file, ec))
        return std::unexpected(Error("The marquee file is gone", entry.file));
    const std::filesystem::path file = std::filesystem::absolute(entry.file, ec).lexically_normal();
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return std::unexpected(Error("The marquee file cannot be read", entry.file));
    std::string prefix(262144, '\0');
    in.read(prefix.data(), static_cast<std::streamsize>(prefix.size()));
    prefix.resize(static_cast<std::size_t>(in.gcount()));
    const auto size = ImageSizeProbe::Probe(prefix);
    if (!size)
        return std::unexpected(Error("The marquee file is not an image the program can read", entry.file));

    MediaRecord record;
    record.SetSource(MediaSource::Pixelcade);
    record.SetMediaType(entry.mediaType);
    record.storageLocation = CacheString(file.generic_string());
    record.fileSize = std::filesystem::file_size(file, ec);
    record.imageWidth = size->width;
    record.imageHeight = size->height;

    ScrapedSlotResolver resolver(document);
    const std::string cacheName = resolver.ResolveGame(*game, false).cacheName;

    std::string problem;
    PixelcadeAcceptResult result;
    GDTransaction transaction(stack, "Accept Pixelcade Marquee");
    GDItem* root = document.Root();
    ScrapedData* scrapedData = root != nullptr ? ScrapedNodes::ScrapedDataOf(*root) : nullptr;
    if (scrapedData == nullptr)
        return std::unexpected(Error("The project has no scraped data"));
    bool created = false;
    ScraperSystem* scraperSystem = ScrapedNodes::FindOrCreateScraperSystem(document, transaction, *scrapedData, *retroSystem, created, problem);
    if (scraperSystem == nullptr)
        return std::unexpected(Error(problem));
    ScraperGame* scraperGame = ScrapedNodes::FindOrCreateScraperGame(document, transaction, *scraperSystem, game->Id(), game->Name(), created, problem);
    if (scraperGame == nullptr)
        return std::unexpected(Error(problem));
    if (scraperGame->CacheName().empty())
    {
        auto scratch = GDRegistry::Instance().Create<ScraperGame>(CreateMode::New);
        scratch->SetCacheName(cacheName);
        MediaNodeEdit::SetFrom(transaction, *scraperGame, *scratch, "CacheName", problem);
    }

    ScraperGameMedia* node = nullptr;
    for (const auto& child : scraperGame->Children())
        if (auto* candidate = dynamic_cast<ScraperGameMedia*>(child.get()); candidate != nullptr && candidate->ConfigRefRef().id == entry.slotId)
        {
            node = candidate;
            break;
        }
    if (node != nullptr)
    {
        const bool same = node->Source() == MediaSource::Pixelcade && node->StorageLocation() == record.storageLocation.text && node->MediaType() == entry.mediaType;
        if (node->Locked() && !same)
            return std::unexpected(Error("The slot '" + entry.slotName + "' of '" + entry.gameName + "' is locked and holds another image"));
        result.changed = MediaNodeEdit::Apply(transaction, *node, record, true, problem);
    }
    else
    {
        node = MediaNodeEdit::CreateGameNode(document, transaction, *scraperGame, record, entry.slotId, true, problem);
        if (node == nullptr)
            return std::unexpected(Error(problem));
        result.nodeCreated = true;
    }
    result.nodeId = node->Id();
    result.changed = result.changed || result.nodeCreated || transaction.Count() > 0;
    if (transaction.Count() > 0)
        transaction.Commit();
    return result;
}

} // namespace RetroManager
