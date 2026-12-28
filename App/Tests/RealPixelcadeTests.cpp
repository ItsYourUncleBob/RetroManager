// An optional look at the Pixelcade matcher on a real collection and a real folder of Pixelcade marquees. It runs only when RETRO_REAL_PROJECT (a
// project folder, loaded in memory and NEVER saved) and RETRO_REAL_PIXELCADE (the folder of marquees, only listed) are set.
//
//   RETRO_REAL_MEDIA_SYSTEM   the system id (default snes)
//
// Counts and times are printed; names and paths never are. Nothing is written anywhere. Without the variables the test returns at once.

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "Data/RetroProject.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDImage.h"
#include "GDLoader.h"
#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Pixelcade/PixelcadeMatcher.h"
#include "Systems/RetroSystemTable.h"

using namespace GenericData;
using namespace RetroManager;

namespace fs = std::filesystem;

namespace
{

std::string RealEnv(const char* name)
{
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr)
        return {};
    std::string text(value);
    std::free(value);
    return text;
}

} // namespace

TEST_CASE("Real project: how many games of a system find a Pixelcade marquee (only with RETRO_REAL_PROJECT and RETRO_REAL_PIXELCADE)")
{
    const std::string folder = RealEnv("RETRO_REAL_PROJECT");
    const std::string marquees = RealEnv("RETRO_REAL_PIXELCADE");
    if (folder.empty() || marquees.empty())
        return;
    REQUIRE(fs::is_directory(fs::path(marquees)));
    std::string systemId = RealEnv("RETRO_REAL_MEDIA_SYSTEM");
    if (systemId.empty())
        systemId = "snes";

    std::expected<RetroSystemTable, Error> table = RetroSystemTable::Load(fs::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE_MESSAGE(table.has_value(), (table ? "" : table.error().ToString()));
    const RetroSystemInfo* info = table->Find(systemId);
    REQUIRE(info != nullptr);
    REQUIRE_FALSE(info->pixelcadeId.empty());

    GDDocument document("RealProject");
    GDLoader loader(GDDescription::Instance());
    const std::expected<void, Error> loaded = loader.LoadProject(document, fs::path(folder));
    REQUIRE_MESSAGE(loaded.has_value(), (loaded ? "" : loaded.error().ToString()));
    auto* project = dynamic_cast<RetroProject*>(document.Root());
    REQUIRE(project != nullptr);

    const RetroSystem* system = nullptr;
    for (const auto& child : project->Children())
        if (auto* data = dynamic_cast<GamesData*>(child.get()))
            for (const auto& inner : data->Children())
                if (auto* systems = dynamic_cast<RetroSystems*>(inner.get()))
                    for (const auto& systemChild : systems->Children())
                        if (auto* candidate = dynamic_cast<RetroSystem*>(systemChild.get()); candidate != nullptr && candidate->Name() == systemId)
                            system = candidate;
    REQUIRE(system != nullptr);

    std::vector<std::string> ids;
    for (const RetroSystemInfo& each : table->Systems())
        ids.push_back(each.pixelcadeId);
    auto start = std::chrono::steady_clock::now();
    const PixelcadeIndex index = PixelcadeIndex::Scan(fs::path(marquees), PixelcadeIndex::HyphenatedIds(ids));
    const double scanSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    REQUIRE(index.Ready());
    const PixelcadeSystemFiles* files = index.Find(info->pixelcadeId);
    std::printf("RETRO_REAL_PIXELCADE: %zu files of %zu systems scanned in %.3f s; %zu files of this system\n", index.FileCount(), index.SystemCount(), scanSeconds,
                files != nullptr ? files->files.size() : std::size_t{0});

    std::size_t all = 0;
    std::size_t included = 0;
    std::size_t exact = 0;
    std::size_t normalised = 0;
    std::size_t questionable = 0;
    std::size_t none = 0;
    std::size_t includedConfident = 0;
    std::size_t includedQuestionable = 0;
    start = std::chrono::steady_clock::now();
    for (const auto& child : system->Children())
    {
        const auto* game = dynamic_cast<const RetroGame*>(child.get());
        if (game == nullptr)
            continue;
        ++all;
        const bool isIncluded = game->IsEffectivelyIncluded();
        if (isIncluded)
            ++included;
        const PixelcadeMatch match = PixelcadeMatcher::Match(index, info->pixelcadeId, fs::path(game->RomPath()).filename().string(), game->Name());
        switch (match.kind)
        {
        case PixelcadeMatch::Kind::Confident:
            (match.score >= 1.0 ? exact : normalised) += 1;
            if (isIncluded)
                ++includedConfident;
            break;
        case PixelcadeMatch::Kind::Questionable:
            ++questionable;
            if (isIncluded)
                ++includedQuestionable;
            break;
        case PixelcadeMatch::Kind::None: ++none; break;
        }
    }
    const double matchSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("RETRO_REAL_PIXELCADE: %zu games (%zu included) matched in %.3f s: %zu exact ROM name, %zu same name normalised, %zu questionable, %zu none\n", all,
                included, matchSeconds, exact, normalised, questionable, none);
    std::printf("RETRO_REAL_PIXELCADE: of the included games %zu confident, %zu questionable, %zu none\n", includedConfident, includedQuestionable,
                included - includedConfident - includedQuestionable);
    CHECK(all == exact + normalised + questionable + none);

    // Decode a few of the system's marquees: they must load, and their sizes say what a marquee mix has to stretch.
    if (files != nullptr)
    {
        std::size_t decoded = 0;
        std::size_t failed = 0;
        std::size_t fullSize = 0;
        int minWidth = 0;
        int maxWidth = 0;
        int minHeight = 0;
        int maxHeight = 0;
        start = std::chrono::steady_clock::now();
        const std::size_t step = std::max<std::size_t>(1, files->files.size() / 25);
        for (std::size_t i = 0; i < files->files.size(); i += step)
        {
            const auto image = GDImage::DecodeFile(files->files[i].path);
            if (!image)
            {
                ++failed;
                continue;
            }
            const int width = (*image)->width;
            const int height = (*image)->height;
            if (width == 1920 && height == 360)
                ++fullSize;
            minWidth = decoded == 0 ? width : std::min(minWidth, width);
            maxWidth = std::max(maxWidth, width);
            minHeight = decoded == 0 ? height : std::min(minHeight, height);
            maxHeight = std::max(maxHeight, height);
            ++decoded;
        }
        std::printf("RETRO_REAL_PIXELCADE: %zu marquees decoded in %.3f s (%zu failed); %zu are 1920 x 360; widths %d to %d, heights %d to %d\n", decoded,
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), failed, fullSize, minWidth, maxWidth, minHeight, maxHeight);
        CHECK(failed == 0);
    }
}
