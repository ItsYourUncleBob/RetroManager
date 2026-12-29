#include "Scraper/Metadata/MetadataApplier.h"

#include <algorithm>
#include <format>
#include <map>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperSystem.h"
#include "GDRegistry.h"
#include "GDRenameCommand.h"
#include "GDSetPropertyCommand.h"
#include "GDTransaction.h"
#include "Scraper/Metadata/MetadataChangePlanner.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

MetadataOrigin OriginOf(MetadataSourceKind source)
{
    return source == MetadataSourceKind::ScreenScraper ? MetadataOrigin::ScrapedScreenScraper : MetadataOrigin::ScrapedLaunchBox;
}

class Session
{
public:
    Session(GDDocument& document, GDTransaction& transaction, MetadataReport& report)
        : m_document(document), m_transaction(transaction), m_report(report), m_scratch(GDRegistry::Instance().Create<RetroGame>(CreateMode::New))
    {
    }

    void Apply(const MetadataGameResult& result, bool scrapeNames);

private:
    void Note(std::string text);
    bool Set(GDObject& object, const char* property, Value value);
    bool EnsureCacheName(RetroGame& game, const MetadataGameResult& result);

    GDDocument& m_document;
    GDTransaction& m_transaction;
    MetadataReport& m_report;
    std::unique_ptr<RetroGame> m_scratch;
};

void Session::Note(std::string text)
{
    if (m_report.notes.size() < 50)
        m_report.notes.push_back(std::move(text));
}

bool Session::Set(GDObject& object, const char* property, Value value)
{
    auto set = GDSetPropertyCommand::Create(object, property, std::move(value));
    if (!set)
    {
        Note(std::format("{} of '{}' could not be set: {}", property, object.Name(), set.error().ToString()));
        return false;
    }
    m_transaction.Execute(std::move(*set));
    return true;
}

// The game's ScraperGame has the name the cache knows the game by (CacheName) before the game is renamed.
bool Session::EnsureCacheName(RetroGame& game, const MetadataGameResult& result)
{
    if (!result.cacheNameIsNew)
        return true;
    GDItem& root = *m_document.Root();
    ScrapedData* scrapedData = ScrapedNodes::ScrapedDataOf(root);
    GDItem* systems = ScrapedNodes::SystemsOf(root);
    RetroSystem* system = systems != nullptr ? ScrapedNodes::FindRetroSystem(*systems, result.systemId) : nullptr;
    if (scrapedData == nullptr || system == nullptr)
        return false;
    bool created = false;
    std::string problem;
    ScraperSystem* scraperSystem = ScrapedNodes::FindOrCreateScraperSystem(m_document, m_transaction, *scrapedData, *system, created, problem);
    ScraperGame* scraperGame =
        scraperSystem != nullptr ? ScrapedNodes::FindOrCreateScraperGame(m_document, m_transaction, *scraperSystem, game.Id(), game.Name(), created, problem) : nullptr;
    if (scraperGame == nullptr)
        return false;
    if (scraperGame->CacheName().empty())
        return Set(*scraperGame, "CacheName", Value::From(result.cacheName));
    return true;
}

void Session::Apply(const MetadataGameResult& result, bool scrapeNames)
{
    auto* game = dynamic_cast<RetroGame*>(m_document.Find(result.gameId));
    if (game == nullptr)
    {
        ++m_report.gamesGone;
        return;
    }
    const MetadataGameState state = MetadataGameState::Read(*game);
    const std::vector<MetadataFieldChange> changes = MetadataChangePlanner::Plan(state, result.merged, scrapeNames);
    if (changes.empty())
    {
        ++m_report.gamesUnchanged;
        return;
    }

    auto& origins = m_scratch->MetadataOriginsMutable();
    origins.assign(game->MetadataOrigins().begin(), game->MetadataOrigins().end());
    std::size_t applied = 0;
    for (const MetadataFieldChange& change : changes)
    {
        bool done = false;
        const char* property = MetadataFields::PropertyName(change.field).data();
        if (change.field == MetadataField::Name)
        {
            if (!EnsureCacheName(*game, result))
            {
                Note(std::format("the name of '{}' was not changed: its cache name could not be fixed", game->Name()));
                continue;
            }
            auto rename = GDRenameCommand::Create(*game, change.text);
            if (!rename)
            {
                Note(std::format("the name of '{}' was not changed: {}", game->Name(), rename.error().ToString()));
                continue;
            }
            m_transaction.Execute(std::move(*rename));
            ++m_report.namesChanged;
            done = true;
        }
        else if (change.field == MetadataField::Rating)
            done = Set(*game, property, Value::From(change.rating));
        else
            done = Set(*game, property, Value::From(change.text));
        if (!done)
            continue;
        ++applied;
        ++m_report.fieldsFilled;
        ++m_report.perField[MetadataFields::Index(change.field)];
        ++m_report.perSource[static_cast<std::size_t>(change.source)];
        ++m_report.perSourceAndField[static_cast<std::size_t>(change.source)][MetadataFields::Index(change.field)];
        bool found = false;
        for (auto& [field, origin] : origins)
        {
            if (field == property)
            {
                origin = OriginOf(change.source);
                found = true;
            }
        }
        if (!found)
            origins.emplace_back(property, OriginOf(change.source));
    }
    if (applied == 0)
        return;
    ++m_report.gamesChanged;
    std::expected<Value, Error> value = m_scratch->GetProperty("MetadataOrigins");
    if (value)
        Set(*game, "MetadataOrigins", std::move(*value));
    else
        Note(std::format("the origins of '{}' could not be recorded: {}", game->Name(), value.error().ToString()));
}

} // namespace

std::expected<MetadataReport, Error> MetadataApplier::Apply(GDDocument& document, GDCommandStack& stack, const MetadataRunResult& run, std::string undoText)
{
    if (dynamic_cast<RetroProject*>(document.Root()) == nullptr)
        return std::unexpected(Error("The document is not a RetroManager project"));

    MetadataReport report;
    report.gamesInScope = run.counts.games;
    report.gamesLookedAt = run.counts.done;
    report.gamesFound = run.counts.found;
    report.gamesNotFound = run.counts.notFound;
    report.gamesAllUser = run.counts.allUser;
    report.gamesSkipped = run.counts.skipped;
    report.requests = run.counts.requests;
    report.storedAnswersRead = run.counts.storedAnswersRead;
    report.screenScraperNotFound = run.counts.screenScraperNotFound;
    report.failedGames = run.counts.failed;
    report.cancelled = run.cancelled;
    report.stoppedEarly = run.stoppedEarly;
    report.stopReason = run.stopReason;
    report.screenScraper = run.screenScraper;
    report.notes = run.notes;
    report.seconds = run.seconds;

    std::map<std::string, std::size_t> failures;
    for (const MetadataGameResult& game : run.games)
    {
        if (!game.failure.empty())
            ++failures[game.failure];
        if (game.outcome == MetadataGameOutcome::NotFound && report.notFound.size() < MetadataReport::MaxListedGames)
            report.notFound.push_back(game.systemId + ": " + game.gameName);
    }
    report.failures.assign(failures.begin(), failures.end());

    const std::string baseText = std::move(undoText);
    GDTransaction transaction(stack, baseText);
    Session session(document, transaction, report);
    for (const MetadataGameResult& game : run.games)
        if (game.outcome == MetadataGameOutcome::Found)
            session.Apply(game, run.scrapeNames);
    report.changed = transaction.Count() > 0;
    // The undo text says what the step did: "Scrape Metadata: 340 field(s) of 120 game(s)".
    transaction.SetText(std::format("{}: {} field(s) of {} game(s)", baseText, report.fieldsFilled, report.gamesChanged));
    transaction.Commit();
    return report;
}

} // namespace RetroManager
