#include "Support/LargeProjectBuilder.h"

#include <array>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Data/Games/GamesConfig.h"
#include "Data/Games/GamesData.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/RetroEnums.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "GDRegistry.h"
#include "ReferenceTypeHandler.h"
#include "Support/TestNewProject.h"
#include "UniqueId.h"

namespace RetroManagerTests
{

using namespace GenericData;
using namespace RetroManager;

namespace
{

struct MediaKind
{
    const char* name;
    GameImageMediaType type;
};

// The media slots every scraped game has records for (as many as the size asks for, in this order).
constexpr std::array<MediaKind, LargeProjectBuilder::MaxMediaPerGame> MediaKinds{{
    {"Screenshot", GameImageMediaType::Screenshot},
    {"BoxFront", GameImageMediaType::BoxFront},
    {"BoxBack", GameImageMediaType::BoxBack},
    {"ClearLogo", GameImageMediaType::ClearLogo},
    {"Marquee", GameImageMediaType::Marquee},
    {"TitleScreen", GameImageMediaType::TitleScreen},
    {"Disc", GameImageMediaType::Disc},
    {"CartFront", GameImageMediaType::CartFront},
    {"FanartBackground", GameImageMediaType::FanartBackground},
    {"Box3D", GameImageMediaType::Box3D},
    {"WheelCarbon", GameImageMediaType::WheelCarbon},
    {"Bezel16x9", GameImageMediaType::Bezel16x9},
}};

constexpr std::array<const char*, 24> Words{{"adventure", "quest", "castle", "dragon", "racing", "puzzle", "galaxy", "warrior", "treasure",
                                             "mystery", "island", "robot", "kingdom", "pilot", "hunter", "legend", "ocean", "thunder",
                                             "shadow", "crystal", "forest", "engine", "arena", "voyage"}};

// Makes a new item of class T, names it, gives it the next deterministic id and adds it under `parent`.
class Maker
{
public:
    template <class T>
    T* Make(GDItem& parent, const std::string& name)
    {
        std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
        created->SetName(name);
        created->SetId(NextId());
        T* raw = created.get();
        if (!parent.AddChild(std::move(created)).has_value())
            throw std::logic_error("LargeProjectBuilder: AddChild failed for " + name);
        return raw;
    }

    UniqueId NextId() { return UniqueId(m_next++); }

private:
    std::uint64_t m_next = 0x0002000000000001;
};

template <class T>
T* FindChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
    {
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    }
    throw std::logic_error("LargeProjectBuilder: a fixed container is missing under " + parent.Name());
}

std::string GameName(int system, int game)
{
    return std::format("Game {:02}{:04}", system, game);
}

std::string HexText(std::uint64_t seed, int digits)
{
    std::string text;
    std::uint64_t state = seed * 0x9E3779B97F4A7C15ull + 0x1234567ull;
    while (static_cast<int>(text.size()) < digits)
    {
        state ^= state >> 29;
        state *= 0xBF58476D1CE4E5B9ull;
        text += std::format("{:016x}", state);
    }
    text.resize(static_cast<std::size_t>(digits));
    return text;
}

// About 400 characters of made-up sentences.
std::string Description(int seed)
{
    std::string text;
    int word = seed;
    while (text.size() < 400)
    {
        text += Words[static_cast<std::size_t>(word % static_cast<int>(Words.size()))];
        text += (word % 7 == 6) ? ". " : " ";
        word += 5 + seed % 3;
    }
    text.resize(400);
    return text;
}

void FillGame(RetroGame& game, const std::string& name, const std::string& systemId, int system, int index, const RetroFolderSource& source)
{
    const int seed = system * 7919 + index;
    const std::string stem = "./media/" + systemId;
    game.SetIsIncluded(index % 3 != 0);
    game.SetRomPath(std::format("./{}.zip", name));
    game.SetDescription(Description(seed));
    game.SetRating(static_cast<float>(seed % 20) / 20.0f);
    game.SetReleaseDate(std::format("{}{:02}{:02}T000000", 1980 + seed % 30, 1 + seed % 12, 1 + seed % 28));
    game.SetDeveloper(std::format("Example Studio {}", seed % 400));
    game.SetPublisher(std::format("Example Publisher {}", seed % 250));
    game.SetGenre(Words[static_cast<std::size_t>(seed % 24)]);
    game.SetPlayers(index % 4 == 0 ? "1-2" : "1");
    game.SetLanguage("en,fr");
    game.SetRegion("us,eu");
    game.SetSortName(name);
    game.SetTags("made-up,generated");
    game.SetScreenScraperId(100000 + seed);
    game.SetCrc32(HexText(static_cast<std::uint64_t>(seed), 8));
    game.SetMd5(HexText(static_cast<std::uint64_t>(seed) + 1, 32));
    game.SetCheevosHash(HexText(static_cast<std::uint64_t>(seed) + 2, 32));
    game.SetImagePath(std::format("{}/images/{}-image.png", stem, name));
    game.SetThumbnailPath(std::format("{}/thumbnails/{}-thumb.png", stem, name));
    game.SetMarqueePath(std::format("{}/marquees/{}-marquee.png", stem, name));
    game.SetFanartPath(std::format("{}/fanart/{}-fanart.jpg", stem, name));
    game.SetBoxbackPath(std::format("{}/boxback/{}-boxback.png", stem, name));
    game.SetVideoPath(std::format("{}/videos/{}-video.mp4", stem, name));
    game.SetManualPath(std::format("{}/manuals/{}-manual.pdf", stem, name));
    game.MetadataOriginsMutable().emplace_back("Description", MetadataOrigin::Scraped);
    game.MetadataOriginsMutable().emplace_back("Developer", MetadataOrigin::Scraped);
    game.SetSourceForRomRef(ObjectRef{source.Id(), nullptr});
    game.SetSourceForImagePathRef(ObjectRef{source.Id(), nullptr});
}

} // namespace

std::expected<LargeProject, Error> LargeProjectBuilder::Build(const LargeProjectSize& size, const RetroSystemTable& table)
{
    if (size.systems < 1 || size.gamesPerSystem < 1 || size.mediaPerGame < 0)
        return std::unexpected(Error("The generated project needs at least one system and one game"));
    if (size.mediaPerGame > MaxMediaPerGame)
        return std::unexpected(Error(std::format("At most {} media records per game can be generated", MaxMediaPerGame)));
    if (static_cast<std::size_t>(size.systems) > table.Systems().size())
        return std::unexpected(Error(std::format("The system table has only {} systems", table.Systems().size())));

    Maker maker;
    LargeProject result;
    result.document = std::make_unique<GDDocument>("Large");
    std::unique_ptr<RetroProject> project = TestNewProject::Create(*result.document);
    project->SetName("Large");
    GamesData* games = FindChild<GamesData>(*project);
    ScraperData* scraper = FindChild<ScraperData>(*project);
    GamesConfig* gamesConfig = FindChild<GamesConfig>(*games);
    RetroSystems* systems = FindChild<RetroSystems>(*games);
    ScraperConfig* scraperConfig = FindChild<ScraperConfig>(*scraper);
    ScrapedData* scraped = FindChild<ScrapedData>(*scraper);

    // The configuration the games and media point at.
    auto* source = maker.Make<RetroFolderSource>(*gamesConfig, "Share Folder");
    source->SetFolderPath("D:/Example/share");
    auto* systemConfig = maker.Make<ScraperSystemConfig>(*scraperConfig, "All Systems");
    auto* gameConfig = maker.Make<ScraperGameConfig>(*systemConfig, "Games");
    std::vector<ScraperGameMediaConfig*> slots;
    for (int kind = 0; kind < size.mediaPerGame; ++kind)
    {
        auto* slot = maker.Make<ScraperGameMediaConfig>(*gameConfig, MediaKinds[static_cast<std::size_t>(kind)].name);
        slot->SetMediaType(MediaKinds[static_cast<std::size_t>(kind)].type);
        slots.push_back(slot);
    }

    for (int s = 0; s < size.systems; ++s)
    {
        const RetroSystemInfo& info = table.Systems()[static_cast<std::size_t>(s)];
        auto* retroSystem = maker.Make<RetroSystem>(*systems, info.id);
        retroSystem->SetSystem(info.id);
        retroSystem->SetIsIncluded(true);
        auto* scraperSystem = maker.Make<ScraperSystem>(*scraped, info.id);
        scraperSystem->SetSystemRef(ObjectRef{retroSystem->Id(), nullptr});
        ++result.systemCount;

        for (int g = 0; g < size.gamesPerSystem; ++g)
        {
            const std::string name = GameName(s, g);
            auto* game = maker.Make<RetroGame>(*retroSystem, name);
            FillGame(*game, name, info.id, s, g, *source);
            ++result.gameCount;
            if (result.firstGame == nullptr)
                result.firstGame = game;
            if (size.scrapedGamesPerSystem >= 0 && g >= size.scrapedGamesPerSystem)
                continue;
            auto* scraperGame = maker.Make<ScraperGame>(*scraperSystem, name);
            scraperGame->SetGameRef(ObjectRef{game->Id(), nullptr});
            scraperGame->SetScreenScraperGameId(std::format("{}", 100000 + s * 7919 + g));
            scraperGame->SetCacheName(name);
            ++result.scraperGameCount;
            if (result.firstScraperGame == nullptr)
                result.firstScraperGame = scraperGame;

            for (int m = 0; m < size.mediaPerGame; ++m)
            {
                const MediaKind& kind = MediaKinds[static_cast<std::size_t>(m)];
                auto* media = maker.Make<ScraperGameMedia>(*scraperGame, kind.name);
                const std::uint64_t seed = static_cast<std::uint64_t>(s) * 1000003u + static_cast<std::uint64_t>(g) * 31u + static_cast<std::uint64_t>(m);
                media->SetMediaType(kind.type);
                media->SetSourceUrl(std::format("https://media.example.invalid/{}/{}/{}.png?id={}", info.id, name, kind.name, seed));
                media->SetCrc(HexText(seed, 8));
                media->SetRegion(m % 2 == 0 ? "us" : "eu");
                media->SetStorageLocation(std::format("{}/{}.png", name, kind.name));
                media->SetFileSize(20000 + seed % 900000);
                media->SetSource(MediaSource::ScreenScraper);
                media->SetHasAlternatives(m % 3 == 0);
                media->SetConfigRefRef(ObjectRef{slots[static_cast<std::size_t>(m)]->Id(), nullptr});
                ++result.mediaCount;
                if (result.firstMedia == nullptr)
                    result.firstMedia = media;
            }
        }
    }

    if (std::expected<void, Error> set = result.document->SetRoot(std::move(project)); !set)
        return std::unexpected(set.error());
    return result;
}

} // namespace RetroManagerTests
