// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include "Data/Scraper/ScraperGameMedia.h"
#include "Scraper/Media/AlternativesFetch.h"
#include "Scraper/Media/MediaAvailability.h"
#include "Scraper/Media/MediaCellBuilder.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace
{

// Two slots (Box, Logo) scraped and applied for "Mystic Quest", then a third slot (Marquee) that nothing has filled.
struct CellPipeline
{
    explicit CellPipeline(const std::string& name) : fixture(name)
    {
        mystic = fixture.AddGame("Mystic Quest");
        box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        logo = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst);
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteLaunchBoxImages();
        fixture.RouteScreenScraperAnswers();
        const ScrapeSnapshot snapshot = fixture.Snapshot();
        const ScrapeRunResult run = fixture.Run(snapshot, 2);
        MediaCacheStore cache(fixture.cacheRoot);
        REQUIRE(cache.Load().has_value());
        auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache, "Scrape");
        REQUIRE(applied.has_value());
    }

    ResolvedSlots Resolve()
    {
        ScrapedSlotResolver resolver(fixture.project.Document());
        return resolver.ResolveGame(*mystic);
    }

    ScrapeRunResult Fetch(const MediaFallback& slot)
    {
        auto snapshot = AlternativesFetch::MakeSnapshot(fixture.project.Document(), fixture.table, *mystic, slot.Id());
        REQUIRE(snapshot.has_value());
        ScrapeEngine engine(fixture.Inputs(), TestScrapeFixture::Options(2));
        auto run = engine.RunAlternatives(*snapshot, fixture.neverCancel, nullptr);
        REQUIRE(run.has_value());
        return std::move(*run);
    }

    TestScrapeFixture fixture;
    RetroGame* mystic = nullptr;
    ScraperGameMediaConfig* box = nullptr;
    ScraperGameMediaConfig* logo = nullptr;
};

const MediaCell* CellOf(const std::vector<MediaCell>& cells, const GenericData::UniqueId& slotId)
{
    for (const MediaCell& cell : cells)
        if (cell.kind != MediaCell::Kind::Orphan && cell.slotId == slotId)
            return &cell;
    return nullptr;
}

} // namespace

TEST_CASE("The cells of a game: resolved, missing with its priority, filled by another type, and orphaned")
{
    CellPipeline pipeline("MediaCellKinds");
    ScraperGameMediaConfig* marquee = pipeline.fixture.AddSlot("Marquee", GameImageMediaType::Marquee, ImageSource::LaunchBoxOnly);
    marquee->SetPriority(MediaPriority::High);
    std::vector<MediaCell> cells = MediaCellBuilder::Build(pipeline.Resolve());
    REQUIRE(cells.size() >= 3);

    const MediaCell* resolved = CellOf(cells, pipeline.box->Id());
    REQUIRE(resolved != nullptr);
    CHECK(resolved->kind == MediaCell::Kind::GameSlot);
    CHECK(resolved->resolved);
    CHECK(resolved->label == "Box");
    CHECK(resolved->sourceText.starts_with("LaunchBox"));
    CHECK(resolved->priorityText.empty());
    CHECK(resolved->lockable);
    CHECK_FALSE(resolved->locked);
    CHECK_FALSE(resolved->nodeId.IsNull());
    CHECK_FALSE(resolved->file.empty());

    const MediaCell* missing = CellOf(cells, marquee->Id());
    REQUIRE(missing != nullptr);
    CHECK(missing->IsMissing());
    CHECK(missing->sourceText == "Missing");
    CHECK(missing->priorityText == "Priority: High");
    CHECK(missing->file.empty());
    CHECK_FALSE(missing->lockable);
    CHECK(missing->nodeId.IsNull());

    // A node of another type than its slot's: "Slot > Type".
    const ResolvedSlots before = pipeline.Resolve();
    const ResolvedSlot* logoSlot = ScrapedSlotResolver::Find(before, pipeline.logo->Id());
    REQUIRE(logoSlot != nullptr);
    REQUIRE(logoSlot->gameNode != nullptr);
    auto* logoNode = const_cast<ScraperGameMedia*>(logoSlot->gameNode);
    logoNode->SetMediaType(GameImageMediaType::Marquee);
    logoNode->SetLocked(true);
    cells = MediaCellBuilder::Build(pipeline.Resolve());
    const MediaCell* filled = CellOf(cells, pipeline.logo->Id());
    REQUIRE(filled != nullptr);
    CHECK(filled->label == "Logo > Marquee");
    CHECK(filled->locked);

    // Unplugged from its slot, the node is an orphan; the slot is missing.
    ObjectRef none;
    logoNode->SetConfigRefRef(none);
    cells = MediaCellBuilder::Build(pipeline.Resolve());
    const MediaCell* unplugged = CellOf(cells, pipeline.logo->Id());
    REQUIRE(unplugged != nullptr);
    CHECK(unplugged->IsMissing());
    const MediaCell& orphan = cells.back();
    CHECK(orphan.kind == MediaCell::Kind::Orphan);
    CHECK(orphan.label == "Marquee (no slot)");
    CHECK(orphan.nodeId == logoNode->Id());
    CHECK(orphan.lockable);
    CHECK(orphan.locked);
    CHECK(orphan.priorityText.empty());
}

TEST_CASE("A missing mix source or system slot shows no priority; a system slot is not lockable")
{
    ResolvedSlots resolved;
    ResolvedSlot mix;
    mix.slotName = "Mix Box";
    mix.label = "Mix Box";
    mix.isMix = true;
    mix.priority = MediaPriority::High;
    resolved.slots.push_back(mix);
    ResolvedSlot system;
    system.slotName = "Logo";
    system.label = "Logo";
    system.isSystemSlot = true;
    system.priority = MediaPriority::High;
    resolved.slots.push_back(system);
    const std::vector<MediaCell> cells = MediaCellBuilder::Build(resolved);
    REQUIRE(cells.size() == 2);
    CHECK(cells[0].isMix);
    CHECK(cells[0].IsMissing());
    CHECK(cells[0].priorityText.empty());
    CHECK(cells[1].kind == MediaCell::Kind::SystemSlot);
    CHECK(cells[1].priorityText.empty());
    CHECK_FALSE(cells[1].lockable);
    CHECK(MediaCellBuilder::PriorityText(MediaPriority::Medium) == "Priority: Medium");
}

TEST_CASE("MediaAvailability reads the cache once, sees a fetch only after Reset, and answers for the slot")
{
    CellPipeline pipeline("MediaCellAvailability");
    MediaAvailability availability(pipeline.fixture.table);
    availability.Reset(pipeline.fixture.cacheRoot);
    CHECK(availability.LoadCount() == 0); // nothing is read until the first question
    const ResolvedSlots resolved = pipeline.Resolve();
    const ResolvedSlot* box = ScrapedSlotResolver::Find(resolved, pipeline.box->Id());
    REQUIRE(box != nullptr);
    const AlternativeAvailability first = availability.ForGameSlot(*pipeline.mystic, resolved, *box);
    CHECK(availability.LoadCount() == 1);
    (void)availability.ForGameSlot(*pipeline.mystic, resolved, *box);
    CHECK(availability.LoadCount() == 1);

    // A fetch adds pictures to the cache: the answer changes after Reset, not before.
    REQUIRE_FALSE(pipeline.Fetch(*pipeline.box).alternatives.empty());
    CHECK(availability.ForGameSlot(*pipeline.mystic, resolved, *box).cache == first.cache);
    availability.Reset(pipeline.fixture.cacheRoot);
    const AlternativeAvailability after = availability.ForGameSlot(*pipeline.mystic, resolved, *box);
    CHECK(availability.LoadCount() == 2);
    CHECK(after.cache);
    CHECK(after.any);

    // Without a folder nothing is known and nothing fails.
    availability.Reset({});
    CHECK_FALSE(availability.ForGameSlot(*pipeline.mystic, resolved, *box).any);
    CHECK(availability.Cache() == nullptr);
}
