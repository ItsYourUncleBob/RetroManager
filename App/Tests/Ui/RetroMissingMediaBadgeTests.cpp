#define _CRT_SECURE_NO_WARNINGS
// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>

#include "Application/GDEUserSettings.h"
#include "Documents/GDEDocumentManager.h"
#include "GDSetPropertyCommand.h"
#include "Options/GDEOptionsStore.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaCacheSession.h"
#include "Scraper/Media/MissingMediaText.h"
#include "Support/TestPng.h"
#include "Tree/GDEProjectTree.h"
#include "Tree/GDEProjectTreeModel.h"
#include "UiScrapeFixture.h"
#include "Views/RetroMissingMediaDecorator.h"
#include "Views/RetroOptions.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

constexpr const char* Alpha = "Games/Systems/snes/Alpha Game";
constexpr const char* Beta = "Games/Systems/snes/Beta Game";
constexpr const char* Gamma = "Games/Systems/snes/Gamma Game";
constexpr const char* Delta = "Games/Systems/snes/Delta Game";
constexpr const char* Hidden = "Games/Systems/snes/Hidden Game";
constexpr const char* Snes = "Games/Systems/snes";
constexpr const char* Nes = "Games/Systems/nes";

// Three slots: Box (High), Logo (Medium), Shot (Low). Games: Alpha, Beta, Gamma, Delta and one that is not included; nes has one game.
struct BadgeFixture
{
    UiScrapeFixture f;

    explicit BadgeFixture(const std::string& name, bool withCache = true, bool withSlots = true, bool open = true) : f(name)
    {
        for (const char* game : {"Alpha Game", "Beta Game", "Gamma Game", "Delta Game"})
            f.data.AddGame(game);
        f.data.AddGame("Hidden Game", nullptr, false);
        f.data.AddGame("Nes Game", f.data.nes);
        if (withSlots)
        {
            f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::High);
            f.data.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::Medium);
            f.data.AddSlot("Shot", GameImageMediaType::Screenshot, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::Low);
        }
        if (open)
            f.Open(withCache);
    }

    GDEProjectTreeModel& Model() { return f.ui.editor->ProjectTree()->Model(); }
    RetroMissingMediaDecorator& Badges() { return f.extensions->Badges(); }
    std::string Suffix(const std::string& path) { return Model().NodeSuffix(Model().NodeFor(&f.ui.Find(path))); }
    std::string Token(const std::string& path) { return Model().NodeSuffixColorToken(Model().NodeFor(&f.ui.Find(path))); }
    std::string Tip(const std::string& path) { return Model().NodeToolTip(Model().NodeFor(&f.ui.Find(path))); }
    std::size_t Undo() { return f.ui.editor->Stack().Count(); }

    std::filesystem::path Png(const std::string& name)
    {
        const std::filesystem::path file = f.ui.folder.Path() / "Local" / name;
        std::filesystem::create_directories(file.parent_path());
        const std::vector<std::byte> bytes = TestPng::Build(12, 8);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return file;
    }

    // Gives the game a local image for each slot named (one undo step each).
    void Fill(const std::string& path, std::initializer_list<const char*> slots)
    {
        auto* game = dynamic_cast<RetroGame*>(&f.ui.Find(path));
        REQUIRE(game != nullptr);
        ScrapedSlotResolver resolver(*f.ui.document);
        const ResolvedSlots resolved = resolver.ResolveGame(*game, true);
        for (const char* name : slots)
        {
            const ResolvedSlot* slot = nullptr;
            for (const ResolvedSlot& candidate : resolved.slots)
                if (candidate.slotName == name)
                    slot = &candidate;
            REQUIRE_MESSAGE(slot != nullptr, name);
            auto used = LocalMedia::UseForGameSlot(*f.ui.document, f.ui.editor->Stack(), RetroSystemTableService::Table(), *game, slot->slotId, Png(std::string(name) + ".png"), false);
            REQUIRE_MESSAGE(used.has_value(), std::string(used ? "" : used.error().Message()));
        }
        f.ui.Settle();
    }
};

} // namespace

TEST_SUITE("RetroMissingMediaBadges")
{
    TEST_CASE("The words: a short mark and a theme token for each priority, and the tooltips")
    {
        CHECK(MissingMediaText::Mark(MediaPriority::High) == " [H]");
        CHECK(MissingMediaText::Mark(MediaPriority::Medium) == " [M]");
        CHECK(MissingMediaText::Mark(MediaPriority::Low) == " [L]");
        CHECK(MissingMediaText::ColorToken(MediaPriority::High) == "@Error");
        CHECK(MissingMediaText::ColorToken(MediaPriority::Medium) == "@Warning");
        CHECK(MissingMediaText::ColorToken(MediaPriority::Low) == "@TextMuted");
        CHECK(MissingMediaText::GameTooltip({{"Screenshot", MediaPriority::Low}, {"Box Front", MediaPriority::High}}) == "Missing: Box Front (High), Screenshot (Low)");
        CHECK(MissingMediaText::GameTooltip({}).empty());
        CHECK(MissingMediaText::SystemTooltip(1, 0, 2) == "3 games miss media: 1 High, 2 Low");
        CHECK(MissingMediaText::SystemTooltip(0, 1, 0) == "1 game miss media: 1 Medium");
        CHECK(MissingMediaText::SystemTooltip(0, 0, 0).empty());
    }

    TEST_CASE("Games show High, Medium or Low by their worst missing slot and nothing when none is missing; the tokens are the theme's")
    {
        BadgeFixture b("UiBadgeMarks");
        CHECK(b.Badges().IsActive());
        // Nothing is scraped: every included game misses its High slot.
        for (const char* game : {Alpha, Beta, Gamma, Delta})
        {
            CHECK(b.Suffix(game) == " [H]");
            CHECK(b.Token(game) == "@Error");
        }
        b.Fill(Beta, {"Box", "Logo"});        // only the Low slot is missing
        b.Fill(Gamma, {"Box"});               // Medium and Low are missing
        b.Fill(Alpha, {"Box", "Logo", "Shot"}); // nothing is missing
        CHECK(b.Suffix(Alpha).empty());
        CHECK(b.Token(Alpha).empty());
        CHECK(b.Suffix(Beta) == " [L]");
        CHECK(b.Token(Beta) == "@TextMuted");
        CHECK(b.Suffix(Gamma) == " [M]");
        CHECK(b.Token(Gamma) == "@Warning");
        CHECK(b.Suffix(Delta) == " [H]");
        // A game that is not included is never marked, and the nes game of the other system is its own.
        CHECK(b.Suffix(Hidden).empty());
        CHECK(b.Suffix("Games/Systems/nes/Nes Game") == " [H]");
        // Rows of other classes carry nothing.
        CHECK(b.Suffix("Games").empty());
    }

    TEST_CASE("A system shows the worst of its included games, and follows when the worst one is fixed")
    {
        BadgeFixture b("UiBadgeSystem");
        CHECK(b.Suffix(Snes) == " [H]");
        CHECK(b.Suffix(Nes) == " [H]");
        CHECK(b.Token(Snes) == "@Error");
        b.Fill(Alpha, {"Box", "Logo", "Shot"});
        b.Fill(Beta, {"Box", "Logo"});
        b.Fill(Gamma, {"Box"});
        CHECK(b.Suffix(Snes) == " [H]"); // Delta
        b.Fill(Delta, {"Box"});
        CHECK(b.Suffix(Snes) == " [M]");
        CHECK(b.Token(Snes) == "@Warning");
        b.Fill(Gamma, {"Logo"});
        b.Fill(Delta, {"Logo"});
        CHECK(b.Suffix(Snes) == " [L]");
        b.Fill(Beta, {"Shot"});
        b.Fill(Gamma, {"Shot"});
        b.Fill(Delta, {"Shot"});
        CHECK(b.Suffix(Snes).empty());
        CHECK(b.Suffix(Nes) == " [H]"); // the other system is not touched

        // A game that is excluded does not count, one that is included again does.
        auto* hidden = &b.f.ui.Find(Hidden);
        CHECK(b.Suffix(Snes).empty());
        auto include = GDSetPropertyCommand::Create(*hidden, "IsIncluded", Value::From(true));
        REQUIRE(include.has_value());
        b.f.ui.editor->Stack().Execute(std::move(*include));
        CHECK(b.Suffix(Hidden) == " [H]");
        CHECK(b.Suffix(Snes) == " [H]");
        b.f.ui.editor->Stack().Undo();
        CHECK(b.Suffix(Hidden).empty());
        CHECK(b.Suffix(Snes).empty());
        // A system that is not included shows nothing, and neither do its games.
        auto exclude = GDSetPropertyCommand::Create(b.f.ui.Find(Nes), "IsIncluded", Value::From(false));
        REQUIRE(exclude.has_value());
        b.f.ui.editor->Stack().Execute(std::move(*exclude));
        CHECK(b.Suffix(Nes).empty());
        CHECK(b.Suffix("Games/Systems/nes/Nes Game").empty());
    }

    TEST_CASE("The tooltips say what is missing, worst first, and count the games of a system")
    {
        BadgeFixture b("UiBadgeTips");
        CHECK(b.Tip(Delta) == "Missing: Box (High), Logo (Medium), Shot (Low)");
        b.Fill(Gamma, {"Box"});
        CHECK(b.Tip(Gamma) == "Missing: Logo (Medium), Shot (Low)");
        b.Fill(Beta, {"Box", "Logo"});
        CHECK(b.Tip(Beta) == "Missing: Shot (Low)");
        b.Fill(Alpha, {"Box", "Logo", "Shot"});
        CHECK(b.Tip(Alpha).empty());
        CHECK(b.Tip(Hidden).empty());
        CHECK(b.Tip(Snes) == "3 games miss media: 1 High, 1 Medium, 1 Low");
        CHECK(b.Tip("Games").empty());
    }

    TEST_CASE("They follow a scrape, a selection, an undo and a redo; each game is computed once between changes")
    {
        UiScrapeFixture f("UiBadgeFollow");
        f.data.AddGame("Mystic Quest");
        f.data.AddGame("Zeta Quest");
        f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::High);
        f.data.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::Low);
        f.Open();
        GDEProjectTreeModel& model = f.ui.editor->ProjectTree()->Model();
        const auto suffix = [&](const char* path) { return model.NodeSuffix(model.NodeFor(&f.ui.Find(path))); };
        const char* mystic = "Games/Systems/snes/Mystic Quest";
        const char* zeta = "Games/Systems/snes/Zeta Quest";
        RetroMissingMediaDecorator& badges = f.extensions->Badges();
        REQUIRE(badges.Index() != nullptr);
        CHECK(suffix(mystic) == " [H]");
        CHECK(suffix(zeta) == " [H]");

        // Asking again does not compute again.
        const auto computed = badges.Index()->GetStats().gamesComputed;
        for (int i = 0; i < 20; ++i)
        {
            (void)suffix(mystic);
            (void)suffix(zeta);
            (void)suffix("Games/Systems/snes");
        }
        CHECK(badges.Index()->GetStats().gamesComputed == computed);

        // A scrape of Mystic Quest fills both slots: the badge goes, Zeta Quest keeps its own.
        f.ui.Select(mystic);
        const std::size_t runs = f.Scrape().RunCount();
        f.Scrape().ScrapeGame();
        REQUIRE(f.WaitForRuns(runs + 1));
        CHECK(suffix(mystic).empty());
        CHECK(suffix(zeta) == " [H]");
        CHECK(suffix("Games/Systems/snes") == " [H]");
        // One undo step undoes the scrape: the badge is back; a redo takes it away again.
        f.ui.editor->Stack().Undo();
        f.ui.Settle();
        CHECK(suffix(mystic) == " [H]");
        f.ui.editor->Stack().Redo();
        f.ui.Settle();
        CHECK(suffix(mystic).empty());
        CHECK(model.NodeToolTip(model.NodeFor(&f.ui.Find(mystic))).empty());

        // A change to one game computes that game again and no other.
        const auto before = badges.Index()->GetStats().gamesComputed;
        (void)suffix(mystic);
        (void)suffix(zeta);
        auto exclude = GDSetPropertyCommand::Create(f.ui.Find(zeta), "IsIncluded", Value::From(false));
        REQUIRE(exclude.has_value());
        f.ui.editor->Stack().Execute(std::move(*exclude));
        (void)suffix(zeta);
        (void)suffix(mystic);
        CHECK(badges.Index()->GetStats().gamesComputed <= before + 2);
        CHECK(suffix(zeta).empty());
        CHECK(suffix("Games/Systems/snes").empty());
    }

    TEST_CASE("The badges are off without a cache folder, without a slot and with the option off, and on again when it is back")
    {
        {
            BadgeFixture noCache("UiBadgeNoCache", false);
            CHECK_FALSE(noCache.Badges().IsActive());
            CHECK(noCache.Suffix(Alpha).empty());
            CHECK(noCache.Tip(Alpha).empty());
            CHECK(noCache.Suffix(Snes).empty());
        }
        {
            BadgeFixture noSlots("UiBadgeNoSlots", true, false);
            CHECK_FALSE(noSlots.Badges().IsActive());
            CHECK(noSlots.Suffix(Alpha).empty());
            CHECK(noSlots.Suffix(Snes).empty());
        }
        BadgeFixture b("UiBadgeOption");
        REQUIRE(b.Badges().IsActive());
        RetroOptions* options = b.f.ui.editor->OptionsStore().Get<RetroOptions>();
        REQUIRE(options != nullptr);
        CHECK(options->ShowMissingMediaBadges());
        CHECK(RetroOptions::ShowMissingMediaBadgesOf(*b.f.ui.editor));
        options->SetShowMissingMediaBadges(false);
        b.Badges().Update(); // the options page's property editor reports its edits through the page's document; a typed setter does not
        CHECK_FALSE(b.Badges().IsActive());
        CHECK(b.Suffix(Alpha).empty());
        CHECK(b.Suffix(Snes).empty());
        CHECK(b.Tip(Alpha).empty());
        options->SetShowMissingMediaBadges(true);
        b.Badges().Update();
        CHECK(b.Badges().IsActive());
        CHECK(b.Suffix(Alpha) == " [H]");
    }

    TEST_CASE("Responsiveness with thousands of games: the first paint of a system, a repaint and an edit")
    {
        // 4000 games by default; RETROMANAGER_BADGE_GAMES makes it bigger for a measurement.
        int count = 4000;
        if (const char* text = std::getenv("RETROMANAGER_BADGE_GAMES"))
            count = std::max(100, std::atoi(text));
        UiScrapeFixture f("UiBadgePerf");
        f.data.AddSlot("Box", GameImageMediaType::BoxFront, ImageSource::LaunchBoxFirst);
        f.data.AddSlot("Logo", GameImageMediaType::ClearLogo, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::Low);
        f.data.AddSlot("Shot", GameImageMediaType::Screenshot, ImageSource::LaunchBoxFirst)->SetPriority(MediaPriority::Medium);
        for (int i = 0; i < count; ++i)
            f.data.AddGame(std::format("Game {:05}", i));
        f.Open();
        GDEProjectTreeModel& model = f.ui.editor->ProjectTree()->Model();
        RetroMissingMediaDecorator& badges = f.extensions->Badges();
        REQUIRE(badges.IsActive());
        std::vector<const GDItem*> games;
        for (const auto& child : dynamic_cast<GDItem&>(f.ui.Find(Snes)).Children())
            games.push_back(child.get());
        REQUIRE(games.size() == static_cast<std::size_t>(count));
        std::vector<GDETreeNodeId> nodes;
        for (const GDItem* game : games)
            nodes.push_back(model.NodeFor(game));

        using Clock = std::chrono::steady_clock;
        const auto milliseconds = [](Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); };
        // What a window shows: about 60 rows.
        auto start = Clock::now();
        for (int i = 0; i < 60; ++i)
            (void)model.NodeSuffix(nodes[static_cast<std::size_t>(i)]);
        const double visible = milliseconds(start);
        // The system row (it needs every game of the system).
        start = Clock::now();
        const std::string systemSuffix = model.NodeSuffix(model.NodeFor(&f.ui.Find(Snes)));
        const double system = milliseconds(start);
        CHECK(systemSuffix == " [H]");
        // Every row.
        start = Clock::now();
        for (const GDETreeNodeId node : nodes)
            (void)model.NodeSuffix(node);
        const double all = milliseconds(start);
        // The same again: remembered.
        start = Clock::now();
        for (const GDETreeNodeId node : nodes)
            (void)model.NodeSuffix(node);
        const double again = milliseconds(start);
        // One edit (one game excluded): the tree asks about what it paints and the system.
        auto exclude = GDSetPropertyCommand::Create(*const_cast<GDItem*>(games[5]), "IsIncluded", Value::From(false));
        REQUIRE(exclude.has_value());
        start = Clock::now();
        f.ui.editor->Stack().Execute(std::move(*exclude));
        const double edit = milliseconds(start);
        start = Clock::now();
        for (int i = 0; i < 60; ++i)
            (void)model.NodeSuffix(nodes[static_cast<std::size_t>(i)]);
        (void)model.NodeSuffix(model.NodeFor(&f.ui.Find(Snes)));
        const double repaint = milliseconds(start);
        MESSAGE(std::format("badges with {} games: 60 rows {:.2f} ms, the system row {:.2f} ms, every row {:.2f} ms ({:.4f} ms a row), again {:.2f} ms, "
                            "an edit {:.2f} ms, repaint after it {:.2f} ms",
                            count, visible, system, all, all / count, again, edit, repaint));
        // Generous bounds: a drawn frame is 16 ms; this is for catching a rescan of everything on every paint.
        CHECK(visible < 250.0);
        CHECK(again < all + 50.0);
        CHECK(edit < 250.0);
        CHECK(repaint < 250.0);
    }
}
