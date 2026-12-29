// An optional look at the text parser on real ScreenScraper answers. It runs only when RETRO_REAL_CACHE (a scrape cache folder) is set: every
// stored answer under <cache>/ScreenScraperCache/Raw/<system>/ is read (never written) and parsed, and the number of answers that give each field is
// printed. Names, texts and paths never are. Without the variable the test returns at once.
//
//   RETRO_REAL_METADATA_MAX   at most this many answers (default 2000)

// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "Data/RetroEnums.h"
#include "Path.h"
#include "Scraper/Metadata/MetadataPreferences.h"
#include "Scraper/Metadata/MetadataText.h"
#include "Scraper/Metadata/ScreenScraperTextParser.h"

using namespace GenericData;
using namespace RetroManager;

namespace fs = std::filesystem;

namespace
{

std::string Env(const char* name)
{
#pragma warning(suppress : 4996)
    const char* value = std::getenv(name);
    return value != nullptr ? std::string(value) : std::string();
}

} // namespace

TEST_CASE("Real ScreenScraper answers give text (only with RETRO_REAL_CACHE)")
{
    const std::string cache = Env("RETRO_REAL_CACHE");
    if (cache.empty())
        return;
    std::size_t limit = 2000;
    if (const std::string text = Env("RETRO_REAL_METADATA_MAX"); !text.empty())
        limit = static_cast<std::size_t>(std::strtoull(text.c_str(), nullptr, 10));

    const fs::path raw = Path::FromUtf8(cache) / "ScreenScraperCache" / "Raw";
    std::error_code ec;
    REQUIRE(fs::is_directory(raw, ec));

    const MetadataPreferences preferences = MetadataPreferences::From({RegionEnum::NorthAmerica, RegionEnum::World, RegionEnum::Europe, RegionEnum::Japan}, {});
    std::size_t answers = 0, failed = 0, empty = 0;
    std::size_t name = 0, description = 0, rating = 0, date = 0, developer = 0, publisher = 0, genre = 0, players = 0, family = 0;
    std::size_t descriptionBytes = 0, badDate = 0, badRating = 0, markup = 0;
    for (fs::recursive_directory_iterator it(raw, ec), end; !ec && it != end && answers < limit; it.increment(ec))
    {
        if (!it->is_regular_file(ec) || it->path().extension() != ".json")
            continue;
        std::ifstream in(it->path(), std::ios::binary);
        const std::string json((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        ++answers;
        const auto parsed = ScreenScraperTextParser::Parse(json, preferences);
        if (!parsed)
        {
            ++failed;
            continue;
        }
        const MetadataText& text = *parsed;
        if (text.IsEmpty())
            ++empty;
        name += text.name ? 1 : 0;
        description += text.description ? 1 : 0;
        rating += text.rating ? 1 : 0;
        date += text.releaseDate ? 1 : 0;
        developer += text.developer ? 1 : 0;
        publisher += text.publisher ? 1 : 0;
        genre += text.genre ? 1 : 0;
        players += text.players ? 1 : 0;
        family += text.family ? 1 : 0;
        if (text.description)
        {
            descriptionBytes += text.description->size();
            // Text that still carries an entity or a tag was not decoded.
            if (text.description->find("&amp;") != std::string::npos || text.description->find("&quot;") != std::string::npos ||
                text.description->find("&#") != std::string::npos || text.description->find("<br") != std::string::npos)
                ++markup;
        }
        if (text.releaseDate && (text.releaseDate->size() != 15 || (*text.releaseDate)[8] != 'T'))
            ++badDate;
        if (text.rating && (*text.rating <= 0.0f || *text.rating > 1.0f))
            ++badRating;
    }
    std::printf("RETRO_REAL_METADATA answers %zu: %zu did not parse, %zu gave no text\n", answers, failed, empty);
    std::printf("RETRO_REAL_METADATA fields: name %zu, description %zu, rating %zu, release date %zu, developer %zu, publisher %zu, genre %zu, players %zu, family %zu\n", name,
                description, rating, date, developer, publisher, genre, players, family);
    std::printf("RETRO_REAL_METADATA description: %zu bytes on average; %zu with markup left; %zu dates not in the game list form; %zu ratings out of range\n",
                description != 0 ? descriptionBytes / description : 0, markup, badDate, badRating);
    std::fflush(stdout);
    CHECK(answers > 0);
    CHECK(failed == 0);
    CHECK(badDate == 0);
    CHECK(badRating == 0);
}
