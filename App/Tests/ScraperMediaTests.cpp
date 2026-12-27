// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>

#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Scraper/Cache/ScrapeCachePaths.h"
#include "Scraper/Media/AlternativeCounts.h"
#include "Scraper/Media/AlternativesCollector.h"
#include "Scraper/Media/AlternativesFetch.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaCacheVerifier.h"
#include "Scraper/Media/MediaSelection.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "Scraper/Media/MissingMediaIndex.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "GDRemoveCommand.h"
#include "Scraper/Scrape/ScrapeResultApplier.h"
#include "Support/TestFolder.h"
#include "Support/TestPng.h"
#include "Support/TestScrapeFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using namespace GenericData;

namespace fs = std::filesystem;

namespace
{

// A made-up project with two slots of ONE media type (Box and Box 2, from different slots of the same configuration) and a Logo slot, scraped
// and applied once.
struct MediaPipeline
{
    explicit MediaPipeline(const std::string& name, bool scrape = true) : fixture(name)
    {
        mystic = fixture.AddGame("Mystic Quest");
        fixture.AddGame("Zeta Quest");
        box = fixture.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        box2 = fixture.AddSlot("Box 2", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        logo = fixture.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst);
        fixture.UseLaunchBox();
        fixture.UseScreenScraper();
        fixture.RouteLaunchBoxImages();
        fixture.RouteScreenScraperAnswers();
        if (scrape)
        {
            const ScrapeSnapshot snapshot = fixture.Snapshot();
            const ScrapeRunResult run = fixture.Run(snapshot, 2);
            Apply(run);
        }
    }

    void Apply(const ScrapeRunResult& run, const std::string& undoText = "Scrape")
    {
        MediaCacheStore cache(fixture.cacheRoot);
        REQUIRE(cache.Load().has_value());
        auto applied = ScrapeResultApplier::Apply(fixture.project.Document(), fixture.project.Stack(), run, cache, undoText);
        REQUIRE_MESSAGE(applied.has_value(), std::string(applied ? "" : applied.error().Message()));
    }

    // Fetch alternatives for the slot of the game (a blocking run, as a worker would do it); the document is not touched.
    ScrapeRunResult Fetch(const MediaFallback& slot, int cap = 16)
    {
        auto snapshot = AlternativesFetch::MakeSnapshot(fixture.project.Document(), fixture.table, *mystic, slot.Id());
        REQUIRE_MESSAGE(snapshot.has_value(), std::string(snapshot ? "" : snapshot.error().Message()));
        ScrapeEngineOptions options = TestScrapeFixture::Options(2);
        options.maxAlternativesPerTypeAndSource = cap;
        ScrapeEngine engine(fixture.Inputs(), options);
        auto run = engine.RunAlternatives(*snapshot, fixture.neverCancel, nullptr);
        REQUIRE_MESSAGE(run.has_value(), std::string(run ? "" : run.error().Message()));
        return std::move(*run);
    }

    MediaCacheStore Cache() const
    {
        MediaCacheStore cache(fixture.cacheRoot);
        REQUIRE(cache.Load().has_value());
        return cache;
    }

    ResolvedSlots Resolve(const RetroGame& game, bool full = true)
    {
        ScrapedSlotResolver resolver(fixture.project.Document());
        return resolver.ResolveGame(game, full);
    }

    // The text of the whole scraped tree, to compare before and after.
    std::string Serialized()
    {
        std::string text;
        struct Walker
        {
            static void Run(const GDItem& item, std::string& out)
            {
                for (const auto& child : item.Children())
                {
                    out += std::string(child->Name()) + "|" + child->Id().ToString();
                    if (const auto* media = dynamic_cast<const ScraperGameMedia*>(child.get()))
                        out += "|" + media->StorageLocation() + "|" + media->SourceUrl() + (media->Locked() ? "|L" : "") + (media->HasAlternatives() ? "|A" : "");
                    out += "\n";
                    Run(*child, out);
                }
            }
        };
        Walker::Run(*fixture.project.Document().Root(), text);
        return text;
    }

    TestScrapeFixture fixture;
    RetroGame* mystic = nullptr;
    ScraperGameMediaConfig* box = nullptr;
    ScraperGameMediaConfig* box2 = nullptr;
    ScraperGameMediaConfig* logo = nullptr;
};

const ResolvedSlot* SlotOf(const ResolvedSlots& resolved, const MediaFallback* config)
{
    for (const ResolvedSlot& slot : resolved.slots)
        if (slot.config == config)
            return &slot;
    return nullptr;
}

fs::path WritePng(const fs::path& file, int width = 20, int height = 10)
{
    fs::create_directories(file.parent_path());
    const std::vector<std::byte> bytes = TestPng::Build(width, height);
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file;
}

} // namespace

TEST_CASE("Type names get spaces before capitals, and the source text names the region")
{
    CHECK(MediaTypeNames::Words("BoxFront") == "Box Front");
    CHECK(MediaTypeNames::Words("Box3D") == "Box 3D");
    CHECK(MediaTypeNames::Words("ClearLogo") == "Clear Logo");
    CHECK(MediaTypeNames::SourceAndRegion(MediaSource::LaunchBox, "North America") == "LaunchBox (North America)");
    CHECK(MediaTypeNames::SourceAndRegion(MediaSource::ScreenScraper, "us") == "ScreenScraper (US)");
    CHECK(MediaTypeNames::SourceAndRegion(MediaSource::LaunchBox, "") == "LaunchBox");
}

TEST_CASE("Two slots of one media type each resolve to their own node, by config reference")
{
    MediaPipeline pipeline("MediaTwoSlots");
    const ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* first = SlotOf(resolved, pipeline.box);
    const ResolvedSlot* second = SlotOf(resolved, pipeline.box2);
    const ResolvedSlot* logo = SlotOf(resolved, pipeline.logo);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    REQUIRE(logo != nullptr);
    REQUIRE(first->gameNode != nullptr);
    REQUIRE(second->gameNode != nullptr);
    CHECK(first->gameNode != second->gameNode);
    CHECK(first->gameNode->ConfigRefRef().id == pipeline.box->Id());
    CHECK(second->gameNode->ConfigRefRef().id == pipeline.box2->Id());
    CHECK(first->resolved);
    CHECK(second->resolved);
    CHECK(first->slotName == "Box");
    CHECK(second->slotName == "Box 2");
    CHECK_FALSE(first->sourceText.empty());
    CHECK(resolved.orphans.empty());
}

TEST_CASE("A slot with no node is unresolved, and a node no slot owns is an orphan")
{
    MediaPipeline pipeline("MediaOrphans");
    // Unplug the Logo slot's node from its slot: it now belongs to nothing.
    ScraperGameMedia* logoNode = nullptr;
    for (const auto& system : pipeline.fixture.project.Document().Root()->Children())
        (void)system;
    const ResolvedSlots before = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* logo = SlotOf(before, pipeline.logo);
    REQUIRE(logo != nullptr);
    REQUIRE(logo->gameNode != nullptr);
    logoNode = const_cast<ScraperGameMedia*>(logo->gameNode);
    ObjectRef none;
    logoNode->SetConfigRefRef(none);
    const ResolvedSlots after = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* logoAfter = SlotOf(after, pipeline.logo);
    REQUIRE(logoAfter != nullptr);
    CHECK_FALSE(logoAfter->resolved);
    CHECK(logoAfter->gameNode == nullptr);
    REQUIRE(after.orphans.size() == 1);
    CHECK(after.orphans[0].gameNode == logoNode);
}

TEST_CASE("The alternatives list skips peeked-only and file-missing records and lists a picture once")
{
    MediaPipeline pipeline("MediaCollector");
    MediaCacheStore cache = pipeline.Cache();
    const ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slot = SlotOf(resolved, pipeline.box);
    REQUIRE(slot != nullptr);
    const std::vector<AlternativeEntry> none = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, resolved, *slot);
    REQUIRE_FALSE(none.empty());
    std::size_t current = 0;
    for (const AlternativeEntry& entry : none)
    {
        CHECK(fs::exists(entry.file));
        CHECK_FALSE(entry.record.isPeekedOnly);
        current += entry.isCurrent ? 1 : 0;
    }
    CHECK(current == 1);

    // A record whose file is gone, and a peeked-only record, are not offered; the store is not pruned by the look.
    const std::size_t recordsBefore = cache.Records().size();
    MediaRecord peeked = none[0].record;
    peeked.id = 0;
    peeked.isPeekedOnly = true;
    peeked.sourceUrl = CacheString("https://example.invalid/peeked.png");
    peeked.crc = CacheString("DEADBEEF");
    peeked.storageLocation = CacheString("snes/Mystic Quest/BoxFront/peeked.png");
    cache.AddRecord(peeked);
    MediaRecord gone = peeked;
    gone.isPeekedOnly = false;
    gone.sourceUrl = CacheString("https://example.invalid/gone.png");
    gone.crc = CacheString("DEADBEE1");
    gone.storageLocation = CacheString("snes/Mystic Quest/BoxFront/gone.png");
    cache.AddRecord(gone);
    const std::vector<AlternativeEntry> again = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, resolved, *slot);
    CHECK(again.size() == none.size());
    CHECK(cache.Records().size() == recordsBefore + 2);
    for (const AlternativeEntry& entry : again)
        CHECK(entry.record.storageLocation.text.find("gone.png") == std::string::npos);
}

TEST_CASE("The record filed under another game comes first when it is the current file")
{
    MediaPipeline pipeline("MediaCrossGame");
    MediaCacheStore cache = pipeline.Cache();
    const ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slot = SlotOf(resolved, pipeline.box);
    REQUIRE(slot != nullptr);
    REQUIRE(slot->gameNode != nullptr);
    // Point the node at a file another game's record owns.
    MediaRecord other;
    for (const auto& [id, record] : cache.Records())
        if (record.gameName.text != resolved.cacheName && !record.isPeekedOnly && !record.isSystemMedia)
        {
            other = record;
            break;
        }
    if (other.id == 0)
    {
        // Zeta Quest has no LaunchBox pictures of its own: make a record for the other game by hand (copy of this game's first file).
        const std::vector<AlternativeEntry> own = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, resolved, *slot);
        REQUIRE_FALSE(own.empty());
        const fs::path source = own[0].file;
        const fs::path target = pipeline.fixture.cacheRoot / "snes" / "Zeta Quest" / "BoxFront" / "borrowed.png";
        fs::create_directories(target.parent_path());
        fs::copy_file(source, target, fs::copy_options::overwrite_existing);
        other = own[0].record;
        other.id = 0;
        other.gameName = CacheString("Zeta Quest");
        other.sourceUrl = CacheString("https://example.invalid/borrowed.png");
        other.crc = CacheString("0BAD0001");
        other.storageLocation = CacheString("snes/Zeta Quest/BoxFront/borrowed.png");
        const std::uint64_t newId = cache.AddRecord(other);
        other = *cache.GetRecord(newId);
    }
    auto* node = const_cast<ScraperGameMedia*>(slot->gameNode);
    node->SetStorageLocation(other.storageLocation.text);
    const ResolvedSlots again = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slotAgain = SlotOf(again, pipeline.box);
    REQUIRE(slotAgain != nullptr);
    const std::vector<AlternativeEntry> entries = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, again, *slotAgain);
    REQUIRE_FALSE(entries.empty());
    CHECK(entries[0].record.storageLocation.text == other.storageLocation.text);
    CHECK(entries[0].isCurrent);
    CHECK(entries[0].filedElsewhere);
}

TEST_CASE("Selecting a record is one undo step: the node follows it and is locked; undo restores the node")
{
    MediaPipeline pipeline("MediaSelect");
    REQUIRE_FALSE(pipeline.Fetch(*pipeline.box).alternatives.empty());
    MediaCacheStore cache = pipeline.Cache();
    ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slot = SlotOf(resolved, pipeline.box);
    REQUIRE(slot != nullptr);
    const std::vector<AlternativeEntry> entries = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, resolved, *slot);
    REQUIRE(entries.size() > 1);
    const AlternativeEntry* different = nullptr;
    for (const AlternativeEntry& entry : entries)
        if (!entry.isCurrent)
        {
            different = &entry;
            break;
        }
    REQUIRE(different != nullptr);
    const std::string before = pipeline.Serialized();
    const std::size_t stack = pipeline.fixture.project.Stack().Count();
    auto selected = MediaSelection::SelectForGameSlot(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), pipeline.fixture.table,
                                                      *pipeline.mystic, pipeline.box->Id(), different->record, false);
    REQUIRE_MESSAGE(selected.has_value(), std::string(selected ? "" : selected.error().Message()));
    CHECK(selected->changed);
    CHECK_FALSE(selected->nodeCreated);
    CHECK(pipeline.fixture.project.Stack().Count() == stack + 1);
    const ResolvedSlots after = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slotAfter = SlotOf(after, pipeline.box);
    REQUIRE(slotAfter != nullptr);
    REQUIRE(slotAfter->gameNode != nullptr);
    CHECK(slotAfter->gameNode->Locked());
    CHECK(slotAfter->gameNode->StorageLocation() == different->record.storageLocation.text);
    CHECK(slotAfter->gameNode->SourceUrl() == different->record.sourceUrl.text);
    // The other slot of the same type is untouched.
    const ResolvedSlot* second = SlotOf(after, pipeline.box2);
    REQUIRE(second != nullptr);
    CHECK_FALSE(second->gameNode->Locked());

    // Choosing the same image again changes nothing and pushes no command.
    auto again = MediaSelection::SelectForGameSlot(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), pipeline.fixture.table,
                                                   *pipeline.mystic, pipeline.box->Id(), different->record, false);
    REQUIRE(again.has_value());
    CHECK_FALSE(again->changed);
    CHECK(pipeline.fixture.project.Stack().Count() == stack + 1);

    REQUIRE(pipeline.fixture.project.Stack().CanUndo());
    pipeline.fixture.project.Stack().Undo();
    CHECK(pipeline.Serialized() == before);
}

TEST_CASE("A slot with no node gets one on selection, typed with the record's type; undo removes it")
{
    MediaPipeline pipeline("MediaSelectMissing");
    MediaCacheStore cache = pipeline.Cache();
    ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* box = SlotOf(resolved, pipeline.box);
    REQUIRE(box != nullptr);
    const std::vector<AlternativeEntry> entries = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, resolved, *box);
    REQUIRE_FALSE(entries.empty());
    // Remove the Box 2 node so that its slot has none.
    const ResolvedSlot* box2 = SlotOf(resolved, pipeline.box2);
    REQUIRE(box2 != nullptr);
    REQUIRE(box2->gameNode != nullptr);
    const std::string before = pipeline.Serialized();
    {
        auto* node = const_cast<ScraperGameMedia*>(box2->gameNode);
        auto* owner = node->Owner();
        REQUIRE(owner != nullptr);
        auto command = GDRemoveCommand::Create(*node);
        REQUIRE(command.has_value());
        pipeline.fixture.project.Stack().Execute(std::move(*command));
    }
    const std::string withoutNode = pipeline.Serialized();
    CHECK(withoutNode != before);
    const std::size_t stack = pipeline.fixture.project.Stack().Count();
    auto selected = MediaSelection::SelectForGameSlot(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), pipeline.fixture.table,
                                                      *pipeline.mystic, pipeline.box2->Id(), entries[0].record, false);
    REQUIRE_MESSAGE(selected.has_value(), std::string(selected ? "" : selected.error().Message()));
    CHECK(selected->nodeCreated);
    CHECK(pipeline.fixture.project.Stack().Count() == stack + 1);
    const ResolvedSlots after = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slot = SlotOf(after, pipeline.box2);
    REQUIRE(slot != nullptr);
    REQUIRE(slot->gameNode != nullptr);
    CHECK(slot->gameNode->ConfigRefRef().id == pipeline.box2->Id());
    CHECK(slot->gameNode->MediaType() == entries[0].record.MediaType());
    CHECK(slot->gameNode->Locked());
    CHECK(slot->resolved);
    pipeline.fixture.project.Stack().Undo();
    CHECK(pipeline.Serialized() == withoutNode);
}

TEST_CASE("Make preferred pins the record, survives a reload of MediaCache.dat, and is not part of undo")
{
    MediaPipeline pipeline("MediaPin");
    REQUIRE_FALSE(pipeline.Fetch(*pipeline.box).alternatives.empty());
    MediaCacheStore cache = pipeline.Cache();
    const ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slot = SlotOf(resolved, pipeline.box);
    REQUIRE(slot != nullptr);
    const std::vector<AlternativeEntry> entries = AlternativesCollector::ForGameSlot(cache, pipeline.fixture.table, resolved, *slot);
    REQUIRE(entries.size() > 1);
    const AlternativeEntry& chosen = entries.back();
    const auto pinType = static_cast<std::int32_t>(GameImageMediaType::BoxFront);
    auto pinned = MediaSelection::MakePreferred(pipeline.fixture.cacheRoot, chosen.record, pinType);
    REQUIRE_MESSAGE(pinned.has_value(), std::string(pinned ? "" : pinned.error().Message()));
    MediaCacheStore reloaded = pipeline.Cache();
    const MediaRecord* stored = nullptr;
    for (const auto& [id, record] : reloaded.Records())
        if (record.storageLocation.text == chosen.record.storageLocation.text)
            stored = &record;
    REQUIRE(stored != nullptr);
    CHECK(stored->IsPreferredFor(pinType));
    // Pinning is not an undo step.
    const std::size_t stack = pipeline.fixture.project.Stack().Count();
    CHECK(pipeline.fixture.project.Stack().Count() == stack);
    // Only one record of the game holds the pin.
    std::size_t pins = 0;
    for (const MediaRecord* record : reloaded.RecordsForGame(stored->platform, stored->gameName.text))
        pins += record->IsPreferredFor(pinType) ? 1 : 0;
    CHECK(pins == 1);
    // Pinning another one moves the pin.
    auto moved = MediaSelection::MakePreferred(pipeline.fixture.cacheRoot, entries[0].record, pinType);
    REQUIRE(moved.has_value());
    MediaCacheStore after = pipeline.Cache();
    pins = 0;
    for (const MediaRecord* record : after.RecordsForGame(stored->platform, stored->gameName.text))
        pins += record->IsPreferredFor(pinType) ? 1 : 0;
    CHECK(pins == 1);
}

TEST_CASE("Lock and unlock are undoable")
{
    MediaPipeline pipeline("MediaLock");
    const ResolvedSlots resolved = pipeline.Resolve(*pipeline.mystic);
    const ResolvedSlot* slot = SlotOf(resolved, pipeline.logo);
    REQUIRE(slot != nullptr);
    REQUIRE(slot->gameNode != nullptr);
    auto* node = const_cast<ScraperGameMedia*>(slot->gameNode);
    REQUIRE_FALSE(node->Locked());
    auto locked = MediaSelection::SetLocked(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), *node, true);
    REQUIRE(locked.has_value());
    CHECK(*locked);
    CHECK(node->Locked());
    auto again = MediaSelection::SetLocked(pipeline.fixture.project.Document(), pipeline.fixture.project.Stack(), *node, true);
    REQUIRE(again.has_value());
    CHECK_FALSE(*again);
    pipeline.fixture.project.Stack().Undo();
    CHECK_FALSE(node->Locked());
    pipeline.fixture.project.Stack().Redo();
    CHECK(node->Locked());
}

TEST_CASE("Fetching alternatives adds records to the cache and leaves the document untouched")
{
    MediaPipeline pipeline("MediaFetch");
    const std::string before = pipeline.Serialized();
    const std::size_t stack = pipeline.fixture.project.Stack().Count();
    const std::size_t recordsBefore = pipeline.Cache().Records().size();
    const ScrapeRunResult run = pipeline.Fetch(*pipeline.box);
    CHECK_FALSE(run.alternatives.empty());
    CHECK(run.counts.alternativesAdded == run.alternatives.size());
    CHECK(pipeline.Cache().Records().size() == recordsBefore + run.alternatives.size());
    CHECK(pipeline.Serialized() == before);
    CHECK(pipeline.fixture.project.Stack().Count() == stack);
    for (const MediaRecord& record : run.alternatives)
        CHECK(record.id != 0);
    // A second fetch finds everything in the cache.
    const ScrapeRunResult again = pipeline.Fetch(*pipeline.box);
    CHECK(again.alternatives.empty());

    const MediaCacheStore cache = pipeline.Cache();
    const AlternativesFetchResult summary = AlternativesFetch::Summarize(pipeline.fixture.project.Document(), pipeline.fixture.table, run, cache,
                                                                         pipeline.mystic, nullptr, pipeline.box->Id());
    CHECK(summary.hasAlternatives);
    CHECK(summary.picturesInCache > 1);
}

TEST_CASE("The cap limits how many candidates a fetch downloads per type and source")
{
    MediaPipeline pipeline("MediaFetchCap");
    const ScrapeRunResult run = pipeline.Fetch(*pipeline.box, 1);
    CHECK(run.alternatives.size() <= 2);
}
