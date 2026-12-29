// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>

#include "Scraper/Metadata/MetadataChangePlanner.h"
#include "Scraper/Metadata/MetadataDate.h"
#include "Scraper/Metadata/MetadataMerger.h"
#include "Scraper/Metadata/MetadataPreferences.h"
#include "Scraper/Metadata/MetadataRegionTable.h"
#include "Scraper/Metadata/MetadataSourceOrder.h"
#include "Scraper/Metadata/MetadataTextCleaner.h"
#include "Scraper/Metadata/ScreenScraperTextParser.h"
#include "Support/TestMetadataData.h"
#include "Support/TestScreenScraperAnswers.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

MetadataPreferences Prefs(std::vector<RegionEnum> regions = {RegionEnum::World, RegionEnum::NorthAmerica, RegionEnum::Europe, RegionEnum::Japan},
                          std::vector<std::string> languages = {})
{
    return MetadataPreferences::From(regions, languages);
}

MetadataText Parse(const std::string& json, const MetadataPreferences& preferences)
{
    auto parsed = ScreenScraperTextParser::Parse(json, preferences);
    REQUIRE_MESSAGE(parsed.has_value(), std::string(parsed ? "" : parsed.error().Message()));
    return *parsed;
}

} // namespace

TEST_CASE("The cleaner decodes entities once, makes line endings LF and trims")
{
    CHECK(MetadataTextCleaner::Clean("Fish &amp; Chips") == "Fish & Chips");
    CHECK(MetadataTextCleaner::Clean("&lt;b&gt; &quot;x&quot; &apos;y&apos;") == "<b> \"x\" 'y'");
    CHECK(MetadataTextCleaner::Clean("caf&#233; &#xE9; &#x1F600;") == "caf\xC3\xA9 \xC3\xA9 \xF0\x9F\x98\x80");
    CHECK(MetadataTextCleaner::Clean("&amp;lt;") == "&lt;");
    // Not an entity: kept as written.
    CHECK(MetadataTextCleaner::Clean("AT&T and &unknown; and &#0; and &#xD800; and & alone") == "AT&T and &unknown; and &#0; and &#xD800; and & alone");
    CHECK(MetadataTextCleaner::Clean("one\r\ntwo\rthree\nfour") == "one\ntwo\nthree\nfour");
    CHECK(MetadataTextCleaner::Clean("  \r\n a\tb \x01\x7f \n ").find('\x01') == std::string::npos);
    CHECK(MetadataTextCleaner::Clean("  \r\n text \n ") == "text");
    CHECK(MetadataTextCleaner::Clean(" \n ").empty());
}

TEST_CASE("Dates of every precision become the game list form")
{
    CHECK(MetadataDate::ToGameListForm("1994").value() == "19940101T000000");
    CHECK(MetadataDate::ToGameListForm("1994-03").value() == "19940301T000000");
    CHECK(MetadataDate::ToGameListForm("1994-03-05").value() == "19940305T000000");
    CHECK(MetadataDate::ToGameListForm("1994-03-05T00:00:00-08:00").value() == "19940305T000000");
    CHECK(MetadataDate::ToGameListForm("1994-03-05T23:59:59+14:00").value() == "19940305T000000");
    CHECK(MetadataDate::ToGameListForm("1994/3/5").value() == "19940305T000000");
    CHECK(MetadataDate::ToGameListForm("1996-02-29").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("1995-02-29").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("1994-13").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("1994-00-10").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("0001-01-01T00:00:00").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("March 1994").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("1994-03-05 and more").has_value());
    CHECK_FALSE(MetadataDate::ToGameListForm("2300").has_value());
}

TEST_CASE("The region table gives the codes and the languages of a region priority")
{
    CHECK(MetadataRegionTable::CodesOf(RegionEnum::NorthAmerica).front() == "us");
    CHECK(MetadataRegionTable::CodesOf(RegionEnum::Any).empty());
    CHECK(MetadataRegionTable::LanguagesOf("jp") == std::vector<std::string_view>{"ja"});
    CHECK(MetadataRegionTable::LanguagesOf("nowhere").empty());
    // The project's order first, the others appended once.
    const auto order = MetadataRegionTable::EffectiveOrder({RegionEnum::Japan, RegionEnum::Any, RegionEnum::Japan});
    CHECK(order == std::vector<RegionEnum>{RegionEnum::Japan, RegionEnum::World, RegionEnum::NorthAmerica, RegionEnum::Europe});
    CHECK(MetadataRegionTable::RegionCodes({RegionEnum::Japan}).front() == "jp");
    // Descriptions: English, then the languages of the project's regions; a configured list replaces that.
    CHECK(MetadataRegionTable::DescriptionLanguages({RegionEnum::Japan, RegionEnum::Europe}, {}) == std::vector<std::string>{"en", "ja", "fr", "de", "es", "it", "nl", "sv", "pt"});
    CHECK(MetadataRegionTable::DescriptionLanguages({}, {}) == std::vector<std::string>{"en"});
    CHECK(MetadataRegionTable::DescriptionLanguages({RegionEnum::Japan}, {"FR", "de", "fr", ""}) == std::vector<std::string>{"fr", "de"});
}

TEST_CASE("The parser reads every text field of a stored ScreenScraper answer")
{
    const MetadataText text = Parse(TestMetadataData::FullAnswer("100", "Example Quest"), Prefs());
    CHECK(text.name.value() == "Example Quest");
    // English first: the entity is decoded, the line endings are LF, the end is trimmed.
    CHECK(text.description.value() == "A made-up game & more.\nSecond line");
    CHECK(text.rating.value() == doctest::Approx(0.85f));
    // World has no date, then North America (year and month): the first region of the priority that has one.
    CHECK(text.releaseDate.value() == "19940301T000000");
    CHECK(text.developer.value() == "Example Works");
    CHECK(text.publisher.value() == "Fictional Games");
    CHECK(text.players.value() == "1-2");
    CHECK(text.genre.value() == "Platform, Action");
    CHECK(text.family.value() == "Example Series");
    // Nothing of the answer's account blocks reaches a field.
    CHECK_FALSE(TestScreenScraperAnswers::LeaksCredential(*text.name + *text.description + *text.developer));
}

TEST_CASE("Names and dates follow the region priority, then any")
{
    const std::string json = TestMetadataData::FullAnswer("100", "Example Quest");
    CHECK(Parse(json, Prefs({RegionEnum::Japan})).name.value() == "Japan Example Quest");
    CHECK(Parse(json, Prefs({RegionEnum::Japan})).releaseDate.value() == "19930101T000000");
    CHECK(Parse(json, Prefs({RegionEnum::Europe})).name.value() == "Europe Example Quest");
    CHECK(Parse(json, Prefs({RegionEnum::Europe})).releaseDate.value() == "19940623T000000");
    // No region at all: World, North America, Europe, Japan.
    CHECK(Parse(json, Prefs({})).name.value() == "Example Quest");
    // A region the answer has nothing for falls through to the next one of the order.
    const std::string onlyEurope = TestMetadataData::Answer("1", R"("noms":[{"region":"fr","text":"Un Jeu"}],"dates":[{"region":"fr","text":"1990-05-01"}])");
    CHECK(Parse(onlyEurope, Prefs({RegionEnum::Japan})).name.value() == "Un Jeu");
    // A region that is in no list at all: the first entry.
    const std::string odd = TestMetadataData::Answer("1", R"("noms":[{"region":"zz","text":"First"},{"region":"yy","text":"Second"}],"dates":[{"region":"zz","text":"junk"},{"region":"yy","text":"2001"}])");
    CHECK(Parse(odd, Prefs()).name.value() == "First");
    // The first date that is a valid one, whatever its region.
    CHECK(Parse(odd, Prefs()).releaseDate.value() == "20010101T000000");
}

TEST_CASE("The description follows the languages: English, the regions' languages, a configured list, then any")
{
    const std::string json = TestMetadataData::FullAnswer("100", "Example Quest");
    CHECK(Parse(json, Prefs()).description.value().starts_with("A made-up game"));
    CHECK(Parse(json, Prefs({RegionEnum::Japan}, {"fr"})).description.value() == "Un jeu invente.");
    // French only: no English and no listed language has it, so the only one is used.
    const std::string french = TestMetadataData::Answer("1", R"("synopsis":[{"langue":"fr","text":"Seulement."}])");
    CHECK(Parse(french, Prefs()).description.value() == "Seulement.");
    // The language of the first region when English is missing.
    const std::string two = TestMetadataData::Answer("1", R"("synopsis":[{"langue":"de","text":"Deutsch"},{"langue":"ja","text":"Nihongo"}])");
    CHECK(Parse(two, Prefs({RegionEnum::Japan})).description.value() == "Nihongo");
    CHECK(Parse(two, Prefs({RegionEnum::Europe})).description.value() == "Deutsch");
    // Genres follow the same languages.
    CHECK(Parse(json, Prefs({RegionEnum::Japan}, {"fr"})).genre.value() == "Plateforme, Action");
}

TEST_CASE("The rating is out of 20 and becomes 0 to 1; none is none")
{
    const auto rating = [](const std::string& note) { return Parse(TestMetadataData::Answer("1", R"("note":)" + note), Prefs()).rating; };
    CHECK(rating(R"({"text":"20"})").value() == doctest::Approx(1.0f));
    CHECK(rating(R"({"text":"10"})").value() == doctest::Approx(0.5f));
    CHECK(rating(R"("15.5")").value() == doctest::Approx(0.775f));
    CHECK(rating("12").value() == doctest::Approx(0.6f));
    CHECK(rating(R"({"text":"25"})").value() == doctest::Approx(1.0f));
    CHECK_FALSE(rating(R"({"text":"0"})").has_value());
    CHECK_FALSE(rating(R"({"text":""})").has_value());
    CHECK_FALSE(rating(R"({"text":"n/a"})").has_value());
}

TEST_CASE("Missing and empty fields are not set, never invented")
{
    const MetadataText none = Parse(TestMetadataData::Answer("1", ""), Prefs());
    CHECK(none.IsEmpty());
    const MetadataText empties = Parse(TestMetadataData::Answer("1", R"("noms":[{"region":"us","text":"  "}],"synopsis":[],"developpeur":{"text":""},"editeur":"","joueurs":{},"genres":[],"familles":[{"id":"1"}],"dates":[{"region":"us","text":"unknown"}])"), Prefs());
    CHECK(empties.IsEmpty());
    // Plain strings work as well as {text} objects, and a number as players.
    const MetadataText plain = Parse(TestMetadataData::Answer("1", R"("developpeur":"Plain Dev","editeur":{"text":"Pub &amp; Co"},"joueurs":2,"genres":[{"id":"1","text":"Puzzle"},"Strategy"])"), Prefs());
    CHECK(plain.developer.value() == "Plain Dev");
    CHECK(plain.publisher.value() == "Pub & Co");
    CHECK(plain.players.value() == "2");
    CHECK(plain.genre.value() == "Puzzle, Strategy");
}

TEST_CASE("A stored answer that is not JSON or has no game is an error")
{
    CHECK_FALSE(ScreenScraperTextParser::Parse("Erreur : not json", Prefs()).has_value());
    CHECK_FALSE(ScreenScraperTextParser::Parse(R"({"response":{}})", Prefs()).has_value());
    CHECK_FALSE(ScreenScraperTextParser::Parse(R"({"response":{"jeu":[]}})", Prefs()).has_value());
}

TEST_CASE("The source order of every choice, and the system's choice over the project's")
{
    using Kind = MetadataSourceKind;
    CHECK(MetadataSourceOrder::For(ImageSource::Any) == std::vector<Kind>{Kind::ScreenScraper, Kind::LaunchBox});
    CHECK(MetadataSourceOrder::For(ImageSource::ScreenScraperFirst) == std::vector<Kind>{Kind::ScreenScraper, Kind::LaunchBox});
    CHECK(MetadataSourceOrder::For(ImageSource::LaunchBoxFirst) == std::vector<Kind>{Kind::LaunchBox, Kind::ScreenScraper});
    CHECK(MetadataSourceOrder::For(ImageSource::ScreenScraperOnly) == std::vector<Kind>{Kind::ScreenScraper});
    CHECK(MetadataSourceOrder::For(ImageSource::LaunchBoxOnly) == std::vector<Kind>{Kind::LaunchBox});
    CHECK(MetadataSourceOrder::For(ImageSource::PixelcadeOnly) == std::vector<Kind>{Kind::ScreenScraper, Kind::LaunchBox});
    CHECK(MetadataSourceOrder::Effective(ImageSource::Any, ImageSource::LaunchBoxOnly) == ImageSource::LaunchBoxOnly);
    CHECK(MetadataSourceOrder::Effective(ImageSource::ScreenScraperOnly, ImageSource::LaunchBoxOnly) == ImageSource::ScreenScraperOnly);
}

namespace
{

MetadataText Source(const char* developer, const char* publisher, std::optional<float> rating = std::nullopt)
{
    MetadataText text;
    if (developer != nullptr)
        text.developer = developer;
    if (publisher != nullptr)
        text.publisher = publisher;
    text.rating = rating;
    return text;
}

} // namespace

TEST_CASE("The merge, per field, for all five source choices")
{
    using Kind = MetadataSourceKind;
    // ScreenScraper has a developer and a rating; LaunchBox has another developer, a publisher and a description.
    MetadataText ss = Source("SS Dev", nullptr, 0.9f);
    MetadataText lb = Source("LB Dev", "LB Pub");
    lb.description = "LB text";

    SUBCASE("ScreenScraper first (and Any): LaunchBox fills only what ScreenScraper left empty")
    {
        for (const ImageSource choice : {ImageSource::Any, ImageSource::ScreenScraperFirst})
        {
            const MetadataMerged merged = MetadataMerger::Merge(MetadataSourceOrder::For(choice), &ss, &lb);
            CHECK(merged.text.developer.value() == "SS Dev");
            CHECK(merged.Source(MetadataField::Developer) == Kind::ScreenScraper);
            CHECK(merged.text.publisher.value() == "LB Pub");
            CHECK(merged.Source(MetadataField::Publisher) == Kind::LaunchBox);
            CHECK(merged.text.description.value() == "LB text");
            CHECK(merged.text.rating.value() == doctest::Approx(0.9f));
            CHECK(merged.Source(MetadataField::Rating) == Kind::ScreenScraper);
            CHECK_FALSE(merged.text.genre.has_value());
            CHECK_FALSE(merged.Source(MetadataField::Genre).has_value());
        }
    }
    SUBCASE("LaunchBox first")
    {
        const MetadataMerged merged = MetadataMerger::Merge(MetadataSourceOrder::For(ImageSource::LaunchBoxFirst), &ss, &lb);
        CHECK(merged.text.developer.value() == "LB Dev");
        CHECK(merged.text.publisher.value() == "LB Pub");
        CHECK(merged.text.rating.value() == doctest::Approx(0.9f));
        CHECK(merged.Source(MetadataField::Rating) == Kind::ScreenScraper);
    }
    SUBCASE("The Only choices never look at the other source")
    {
        const MetadataMerged onlySs = MetadataMerger::Merge(MetadataSourceOrder::For(ImageSource::ScreenScraperOnly), &ss, &lb);
        CHECK(onlySs.text.developer.value() == "SS Dev");
        CHECK_FALSE(onlySs.text.publisher.has_value());
        CHECK_FALSE(onlySs.text.description.has_value());
        const MetadataMerged onlyLb = MetadataMerger::Merge(MetadataSourceOrder::For(ImageSource::LaunchBoxOnly), &ss, &lb);
        CHECK(onlyLb.text.developer.value() == "LB Dev");
        CHECK_FALSE(onlyLb.text.rating.has_value());
    }
    SUBCASE("A source that was not asked (null) gives nothing")
    {
        const MetadataMerged merged = MetadataMerger::Merge(MetadataSourceOrder::For(ImageSource::Any), nullptr, &lb);
        CHECK(merged.text.developer.value() == "LB Dev");
        CHECK(MetadataMerger::Merge(MetadataSourceOrder::For(ImageSource::Any), nullptr, nullptr).text.IsEmpty());
    }
    SUBCASE("The second source is needed only for a wanted field the first left empty")
    {
        CHECK(MetadataMerger::NeedsNext(ss, {MetadataField::Developer, MetadataField::Publisher}));
        CHECK_FALSE(MetadataMerger::NeedsNext(ss, {MetadataField::Developer, MetadataField::Rating}));
        CHECK_FALSE(MetadataMerger::NeedsNext(ss, {}));
    }
}

namespace
{

MetadataGameState State()
{
    MetadataGameState state;
    state.name = "Example Quest (USA)";
    state.description = "from the source";
    state.developer = "Source Dev";
    state.rating = 0.5f;
    return state;
}

MetadataMerged Merged()
{
    MetadataText text;
    text.name = "Example Quest";
    text.description = "scraped text";
    text.developer = "Source Dev";
    text.publisher = "Scraped Pub";
    text.rating = 0.5f;
    return MetadataMerger::Merge({MetadataSourceKind::ScreenScraper}, &text, nullptr);
}

const MetadataFieldChange* Find(const std::vector<MetadataFieldChange>& changes, MetadataField field)
{
    for (const MetadataFieldChange& change : changes)
        if (change.field == field)
            return &change;
    return nullptr;
}

} // namespace

TEST_CASE("The plan replaces what is not the user's, leaves equal and empty values, and the name only when asked")
{
    MetadataGameState state = State();
    const MetadataMerged merged = Merged();

    const auto plan = MetadataChangePlanner::Plan(state, merged, false);
    CHECK(Find(plan, MetadataField::Description) != nullptr);
    CHECK(Find(plan, MetadataField::Publisher) != nullptr);
    // The same developer and the same rating: nothing to do; the name is not asked for.
    CHECK(Find(plan, MetadataField::Developer) == nullptr);
    CHECK(Find(plan, MetadataField::Rating) == nullptr);
    CHECK(Find(plan, MetadataField::Name) == nullptr);
    // A field the sources have nothing for (Genre, Players...) is not in the plan: the game's value stays whatever it is.
    CHECK(plan.size() == 2);

    CHECK(Find(MetadataChangePlanner::Plan(state, merged, true), MetadataField::Name) != nullptr);

    SUBCASE("every origin but User is replaced")
    {
        for (const MetadataOrigin origin : {MetadataOrigin::Source, MetadataOrigin::Scraped, MetadataOrigin::Identified, MetadataOrigin::ScrapedScreenScraper,
                                             MetadataOrigin::ScrapedLaunchBox})
        {
            state.origins[MetadataFields::Index(MetadataField::Description)] = origin;
            CHECK(Find(MetadataChangePlanner::Plan(state, merged, true), MetadataField::Description) != nullptr);
        }
    }
    SUBCASE("a field of origin User is never changed, a name of origin User neither")
    {
        state.origins[MetadataFields::Index(MetadataField::Description)] = MetadataOrigin::User;
        state.origins[MetadataFields::Index(MetadataField::Name)] = MetadataOrigin::User;
        const auto plan2 = MetadataChangePlanner::Plan(state, merged, true);
        CHECK(Find(plan2, MetadataField::Description) == nullptr);
        CHECK(Find(plan2, MetadataField::Name) == nullptr);
        CHECK(Find(plan2, MetadataField::Publisher) != nullptr);
        const auto wanted = MetadataChangePlanner::WantedFields(state, true);
        CHECK(std::ranges::find(wanted, MetadataField::Description) == wanted.end());
        CHECK(std::ranges::find(wanted, MetadataField::Name) == wanted.end());
        CHECK(std::ranges::find(wanted, MetadataField::Genre) != wanted.end());
    }
    SUBCASE("a rating moves when it differs by more than the rounding")
    {
        state.rating = 0.5004f;
        CHECK(Find(MetadataChangePlanner::Plan(state, merged, false), MetadataField::Rating) == nullptr);
        state.rating = 0.0f;
        const auto changes = MetadataChangePlanner::Plan(state, merged, false);
        REQUIRE(Find(changes, MetadataField::Rating) != nullptr);
        CHECK(Find(changes, MetadataField::Rating)->rating == doctest::Approx(0.5f));
    }
    SUBCASE("every field the user owns leaves nothing to ask for")
    {
        for (const MetadataField field : MetadataFields::All())
            state.origins[MetadataFields::Index(field)] = MetadataOrigin::User;
        CHECK(MetadataChangePlanner::WantedFields(state, true).empty());
        CHECK(MetadataChangePlanner::Plan(state, merged, true).empty());
    }
}
