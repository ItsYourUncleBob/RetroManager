// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/Media/AlternativeCounts.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Support/TestPng.h"
#include "Support/TestScreenScraperAnswers.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace
{

// One media entry of a made-up ScreenScraper answer.
struct AnswerMedia
{
    std::string type;
    std::string region;
    std::string crc;
};

// jeuInfos.php of a made-up game with the given media entries.
std::string AnswerOf(const std::vector<AnswerMedia>& medias)
{
    std::string list;
    int id = 1;
    for (const AnswerMedia& media : medias)
    {
        list += std::string(list.empty() ? "" : ",") + R"({"id":")" + std::to_string(id++) + R"(","type":")" + media.type + R"(","parent":"jeu","region":")" +
                media.region + R"(","crc":")" + media.crc + R"(","size":"2048","format":"png"})";
    }
    return R"({"header":{"APIversion":"2.0","commandRequested":")" + TestScreenScraperAnswers::EchoedCommand() + R"(","success":"true","error":""},)"
           R"("response":{"serveurs":{"cpu1":"10","threadsmin":"20","maxthreadfornonmember":"1"},)"
           R"("ssuser":{"id":")" + std::string(TestScreenScraperAnswers::UserName) + R"(","niveau":"3","maxthreads":"4","requeststoday":"120"},)"
           R"("jeu":{"id":"12345","romid":"777","notgame":"false","noms":[{"region":"wor","text":"Mystic Quest"}],)"
           R"("systeme":{"id":"4","text":"Example System"},"medias":[)" + list + R"(]}}})";
}

// The same with every entry of one type: (region, crc) each.
std::string AnswerWith(const std::string& type, const std::vector<std::pair<std::string, std::string>>& medias)
{
    std::vector<AnswerMedia> all;
    for (const auto& [region, crc] : medias)
        all.push_back({type, region, crc});
    return AnswerOf(all);
}

std::string Video()
{
    std::string bytes("\0\0\0\x18" "ftypmp42\0\0\0\0mp42isom", 24);
    bytes.resize(3000, 'v');
    return bytes;
}

std::string Png()
{
    const std::vector<std::byte> bytes = TestPng::Build(32, 24);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

// A made-up project: Mystic Quest (also in the made-up LaunchBox data) and one slot per test, ScreenScraper answering as the test routes it.
struct StoredFixture : TestScrapeFixture
{
    explicit StoredFixture(const std::string& name, bool launchBoxData = false) : TestScrapeFixture(name)
    {
        game = AddGame("Mystic Quest");
        if (launchBoxData)
        {
            UseLaunchBox();
            RouteLaunchBoxImages();
        }
        else
            NoLaunchBox();
        UseScreenScraper();
        RouteScreenScraperAnswers();
        http.Route("mediaJeu.php", TestScrapeHttp::Answer(200, Png()));
    }

    void Answer(const std::string& text) { http.Route("jeuInfos.php", TestScrapeHttp::Answer(200, text)); }

    // Scrapes and applies; the result of the one run.
    ScrapeRunResult ScrapeAndApply()
    {
        const ScrapeRunResult run = Run(Snapshot());
        const auto applied = ScrapeResultApplier::Apply(project.Document(), project.Stack(), run);
        REQUIRE_MESSAGE(applied.has_value(), std::string(applied ? "" : applied.error().Message()));
        return run;
    }

    ScraperGameMedia* NodeOf(const MediaFallback& slot)
    {
        ScrapedSlotResolver resolver(project.Document());
        const ResolvedSlots resolved = resolver.ResolveGame(*game, false);
        for (const ResolvedSlot& candidate : resolved.slots)
            if (candidate.config == &slot)
                return const_cast<ScraperGameMedia*>(candidate.gameNode);
        return nullptr;
    }

    // What the Media tab's icon says for the slot now (the stores as the run left them).
    AlternativeAvailability Icon(const MediaFallback& slot)
    {
        ScrapedSlotResolver resolver(project.Document());
        const ResolvedSlots resolved = resolver.ResolveGame(*game, true);
        const ResolvedSlot* found = ScrapedSlotResolver::Find(resolved, slot.Id());
        REQUIRE(found != nullptr);
        AlternativeCounts counts(table, media.get(), shards.get(), launchBox.get());
        return counts.ForGameSlot(*game, resolved, *found);
    }

    RetroGame* game = nullptr;
};

} // namespace

TEST_CASE("A scrape stores for a single-candidate video and manual what the icon says: no alternatives")
{
    StoredFixture fixture("StoredVideoManual");
    ScraperGameMediaConfig* video = fixture.AddSlot("Video", GameImageMediaType::Video, ImageSource::ScreenScraperOnly);
    ScraperGameMediaConfig* manual = fixture.AddSlot("Manual", GameImageMediaType::Manual, ImageSource::ScreenScraperOnly);
    fixture.Answer(TestScreenScraperAnswers::GameInfoWithFiles("3000", "2000"));
    fixture.http.Route("mediaManuelJeu.php", TestScrapeHttp::Answer(200, "%PDF-1.4\n" + std::string(1991, 'm')));
    fixture.http.Route("media=video", TestScrapeHttp::Answer(200, Video()));
    const ScrapeRunResult run = fixture.ScrapeAndApply();
    REQUIRE(TestScrapeFixture::Count(run, ScrapeOutcome::Downloaded) == 2);
    for (const ScraperGameMediaConfig* slot : {video, manual})
    {
        INFO("slot " << slot->Name());
        const ScraperGameMedia* node = fixture.NodeOf(*slot);
        REQUIRE(node != nullptr);
        const AlternativeAvailability icon = fixture.Icon(*slot);
        CHECK_FALSE(icon.any);
        CHECK(node->HasAlternatives() == icon.any);
        const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", slot->Name());
        REQUIRE(result != nullptr);
        CHECK(result->alternativesKnown);
        CHECK_FALSE(result->hasAlternatives);
    }
}

TEST_CASE("A scrape stores for a single-candidate picture what the icon says: no alternatives")
{
    StoredFixture fixture("StoredSinglePicture");
    ScraperGameMediaConfig* box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.Answer(AnswerWith("box-2D", {{"wor", "AABBCCDD"}}));
    fixture.ScrapeAndApply();
    const ScraperGameMedia* node = fixture.NodeOf(*box);
    REQUIRE(node != nullptr);
    const AlternativeAvailability icon = fixture.Icon(*box);
    CHECK_FALSE(icon.any);
    CHECK_FALSE(node->HasAlternatives());
}

TEST_CASE("A picture with several ScreenScraper regions of which one was downloaded has alternatives, stored and on the icon")
{
    StoredFixture fixture("StoredSeveralRegions");
    ScraperGameMediaConfig* box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.Answer(AnswerWith("box-2D", {{"wor", "AABBCCDD"}, {"us", "11223344"}, {"eu", "55667788"}}));
    const ScrapeRunResult run = fixture.ScrapeAndApply();
    // One picture is in the cache: the cache alone would say no.
    CHECK(fixture.media->CountForGameAndType(fixture.table.Find("snes")->cacheId, "Mystic Quest", static_cast<std::int32_t>(GameImageMediaType::BoxFront)) == 1);
    const ScraperGameMedia* node = fixture.NodeOf(*box);
    REQUIRE(node != nullptr);
    const AlternativeAvailability icon = fixture.Icon(*box);
    CHECK(icon.any);
    CHECK_FALSE(icon.cache);
    CHECK(icon.screenScraper);
    CHECK(node->HasAlternatives());
    CHECK(node->HasAlternatives() == icon.any);
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->hasAlternatives);
}

TEST_CASE("A picture with one ScreenScraper and one LaunchBox candidate has alternatives, stored and on the icon")
{
    StoredFixture fixture("StoredScreenScraperAndLaunchBox", true);
    ScraperGameMediaConfig* logo = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::ScreenScraperFirst);
    // The made-up LaunchBox data has exactly one clear logo for Mystic Quest.
    fixture.Answer(AnswerWith("wheel", {{"wor", "CCCC0001"}}));
    fixture.ScrapeAndApply();
    const ScraperGameMedia* node = fixture.NodeOf(*logo);
    REQUIRE(node != nullptr);
    CHECK(node->Source() == MediaSource::ScreenScraper);
    const AlternativeAvailability icon = fixture.Icon(*logo);
    CHECK(icon.any);
    CHECK(icon.launchBox);
    CHECK_FALSE(icon.screenScraper);
    CHECK(node->HasAlternatives());
}

TEST_CASE("A source setting that does not ask LaunchBox leaves its images out of the stored value and the icon alike")
{
    StoredFixture fixture("StoredSourceSetting", true);
    ScraperGameMediaConfig* logo = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::ScreenScraperOnly);
    fixture.Answer(AnswerWith("wheel", {{"wor", "CCCC0001"}}));
    fixture.ScrapeAndApply();
    const ScraperGameMedia* node = fixture.NodeOf(*logo);
    REQUIRE(node != nullptr);
    const AlternativeAvailability icon = fixture.Icon(*logo);
    CHECK_FALSE(icon.any);
    CHECK_FALSE(node->HasAlternatives());
}

TEST_CASE("The stored value is worked out when the run is over, so an answer a later slot of the game fetched counts")
{
    StoredFixture fixture("StoredLateAnswer", true);
    // The logo slot is first and is filled from LaunchBox (which has one logo), without ScreenScraper being asked. The box slot after it asks ScreenScraper,
    // whose answer also lists a logo: when the logo's value is worked out, that answer is there, and the icon (which reads it) agrees.
    ScraperGameMediaConfig* logo = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst);
    fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.Answer(AnswerOf({{"wheel", "wor", "CCCC0001"}, {"box-2D", "wor", "AABBCCDD"}}));
    const ScrapeRunResult run = fixture.ScrapeAndApply();
    const ScraperGameMedia* logoNode = fixture.NodeOf(*logo);
    REQUIRE(logoNode != nullptr);
    CHECK(logoNode->Source() == MediaSource::LaunchBox);
    const AlternativeAvailability icon = fixture.Icon(*logo);
    CHECK(icon.screenScraper);
    CHECK(icon.any);
    CHECK(logoNode->HasAlternatives());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Logo");
    REQUIRE(result != nullptr);
    CHECK(result->hasAlternatives);
}

TEST_CASE("A second scrape that changes nothing makes no undo step, and a node the scrape did not make keeps its flag")
{
    StoredFixture fixture("StoredSecondScrape");
    ScraperGameMediaConfig* box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.Answer(AnswerWith("box-2D", {{"wor", "AABBCCDD"}, {"us", "11223344"}}));
    fixture.ScrapeAndApply();
    ScraperGameMedia* node = fixture.NodeOf(*box);
    REQUIRE(node != nullptr);
    CHECK(node->HasAlternatives());
    const std::size_t steps = fixture.project.Stack().Count();
    const ScrapeRunResult again = fixture.Run(fixture.Snapshot());
    CHECK(again.slots.empty());
    const auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), again);
    REQUIRE(applied.has_value());
    CHECK_FALSE(applied->changed);
    CHECK(fixture.project.Stack().Count() == steps);
    CHECK(node->HasAlternatives());
}

TEST_CASE("A local file and a result of a run that does not work the value out leave the node's flag as it is")
{
    StoredFixture fixture("StoredNotKnown");
    ScraperGameMediaConfig* box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::ScreenScraperOnly);
    fixture.Answer(AnswerWith("box-2D", {{"wor", "AABBCCDD"}, {"us", "11223344"}}));
    ScrapeRunResult run = fixture.Run(fixture.Snapshot());
    const ScrapeSlotResult* result = TestScrapeFixture::Find(run, "Mystic Quest", "Box");
    REQUIRE(result != nullptr);
    CHECK(result->alternativesKnown);
    // The same result without the value (as a run from before would hand it over): the node is made with the default.
    for (ScrapeSlotResult& slot : run.slots)
    {
        slot.alternativesKnown = false;
        slot.hasAlternatives = false;
    }
    const auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run);
    REQUIRE(applied.has_value());
    const ScraperGameMedia* node = fixture.NodeOf(*box);
    REQUIRE(node != nullptr);
    CHECK_FALSE(node->HasAlternatives());
    CHECK(applied->gameMediaWithAlternatives == 0);
}
