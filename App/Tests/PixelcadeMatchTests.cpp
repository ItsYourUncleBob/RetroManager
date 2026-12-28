// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <fstream>

#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Pixelcade/PixelcadeMatcher.h"
#include "Scraper/Pixelcade/PixelcadeNames.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

void Touch(const fs::path& file)
{
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out << "x";
}

// A marquee folder with the given file names (any content: the index never opens them).
struct Marquees
{
    Marquees(const std::string& name, const std::vector<std::string>& names) : folder(name)
    {
        for (const std::string& file : names)
            Touch(folder.Path() / file);
        index = PixelcadeIndex::Scan(folder.Path());
    }

    PixelcadeMatch Match(std::string_view id, std::string_view rom, std::string_view title) const { return PixelcadeMatcher::Match(index, id, rom, title); }

    TestFolder folder;
    PixelcadeIndex index;
};

} // namespace

TEST_CASE("Names are normalised like the old tool: brackets gone, case and accents folded, other characters one space")
{
    CHECK(PixelcadeNames::Normalize("Mystic Quest (USA) [!]") == "mystic quest");
    CHECK(PixelcadeNames::Normalize("  Zeta-Quest:  The  Sequel!! ") == "zeta quest the sequel");
    CHECK(PixelcadeNames::Normalize("Caf\xC3\xA9 Fighter") == "cafe fighter");
    CHECK(PixelcadeNames::Normalize("(only brackets)").empty());
    CHECK(PixelcadeNames::Normalize("").empty());
    CHECK(PixelcadeNames::Words("a bb ccc") == std::vector<std::string>{"a", "bb", "ccc"});
    CHECK(PixelcadeNames::Words("").empty());
}

TEST_CASE("The fuzzy score: equal 1, a name that starts the other 0.70 to 0.84 (never confident), whole words inside 0.65+, shared words at most 0.4")
{
    CHECK(PixelcadeNames::FuzzyScore("mystic quest", "mystic quest") == doctest::Approx(1.0));
    CHECK(PixelcadeNames::FuzzyScore("sonic", "sonic the hedgehog") == doctest::Approx(0.70 + 0.14 * 5.0 / 18.0));
    // Even a name that is almost the whole file name stays below the confident threshold: "mystic quest" is not "mystic quest 2".
    CHECK(PixelcadeNames::FuzzyScore("mystic quest", "mystic quest 2") < 0.85);
    CHECK(PixelcadeNames::FuzzyScore("hedgehog", "sonic the hedgehog") == doctest::Approx(0.65 + 0.15 * 8.0 / 18.0));
    CHECK(PixelcadeNames::FuzzyScore("quest", "mystic quest ii") == doctest::Approx(0.65 + 0.15 * 5.0 / 15.0));
    CHECK(PixelcadeNames::FuzzyScore("mystic quest ii", "mystic quest") == doctest::Approx(0.4 * 2.0 / 3.0));
    // A prefix must end at a word: "myst" is not a whole word of "mystic quest".
    CHECK(PixelcadeNames::FuzzyScore("myst", "mystic quest") == doctest::Approx(0.0));
    CHECK(PixelcadeNames::FuzzyScore("", "mystic quest") == doctest::Approx(0.0));
    CHECK(PixelcadeNames::FuzzyScore("mystic quest", "") == doctest::Approx(0.0));
    CHECK(PixelcadeNames::FuzzyScore("alpha", "beta gamma") == doctest::Approx(0.0));
}

TEST_CASE("The index reads one folder, not recursively, by '<system>-<rom>' and the extensions jpg, jpeg and png in any case")
{
    Marquees m("PixelcadeIndexScan", {"snes-Mystic Quest.png", "SNES-Zeta Quest.JPG", "snes-Zeta Quest.png", "nes-Demo Puzzle.jpeg", "NES-Other-Game.PNG",
                                       "readme.txt", "snes-.png", "-lost.png", "nodash.png", "snes-Mystic Quest.gif", "sub/snes-Deep.png"});
    REQUIRE(m.index.GetState() == PixelcadeIndex::State::Ready);
    CHECK(m.index.StateText().empty());
    CHECK(m.index.FileCount() == 5);
    CHECK(m.index.SystemCount() == 2);
    const PixelcadeSystemFiles* snes = m.index.Find("SNES");
    REQUIRE(snes != nullptr);
    REQUIRE(snes->files.size() == 3);
    // Sorted by file name; the ROM part is what follows the FIRST dash.
    CHECK(snes->files[0].fileName == "SNES-Zeta Quest.JPG");
    CHECK(snes->files[0].rom == "Zeta Quest");
    CHECK(snes->files[1].fileName == "snes-Mystic Quest.png");
    const PixelcadeSystemFiles* nes = m.index.Find("nes");
    REQUIRE(nes != nullptr);
    CHECK(nes->files.size() == 2);
    // Upper case sorts first.
    CHECK(nes->files[0].rom == "Other-Game");
    CHECK(nes->files[1].rom == "Demo Puzzle");
    CHECK(m.index.Find("gba") == nullptr);
    CHECK(m.index.Find("") == nullptr);
}

TEST_CASE("A system id that contains a hyphen is found by its known prefix, not split at the first hyphen")
{
    TestFolder folder("PixelcadeIndexHyphen");
    for (const char* file : {"sega_sg-1000-Alpha Quest.png", "SEGA_SG-1000-Beta Quest.jpg", "sega_sg-Other Game.png", "snes-Mystic Quest.png"})
        Touch(folder.Path() / file);
    const std::vector<std::string> ids = PixelcadeIndex::HyphenatedIds({"snes", "sega_sg-1000", "SEGA_SG-1000", "", "sega_sg"});
    REQUIRE(ids.size() == 1);
    CHECK(ids[0] == "sega_sg-1000");
    const PixelcadeIndex index = PixelcadeIndex::Scan(folder.Path(), ids);
    const PixelcadeSystemFiles* sg1000 = index.Find("sega_sg-1000");
    REQUIRE(sg1000 != nullptr);
    CHECK(sg1000->files.size() == 2);
    CHECK(sg1000->files[0].rom == "Beta Quest");
    const PixelcadeSystemFiles* sg = index.Find("sega_sg");
    REQUIRE(sg != nullptr);
    REQUIRE(sg->files.size() == 1);
    CHECK(sg->files[0].rom == "Other Game");
    CHECK(PixelcadeMatcher::Match(index, "sega_sg-1000", "./Alpha Quest.sg", "Alpha Quest").kind == PixelcadeMatch::Kind::Confident);
    // Without the known ids the old rule applies.
    const PixelcadeIndex plain = PixelcadeIndex::Scan(folder.Path());
    CHECK(plain.Find("sega_sg-1000") == nullptr);
    CHECK(plain.Find("sega_sg")->files.size() == 3);
}

TEST_CASE("A folder that is not set or not there is a state of its own, never a crash or an empty answer")
{
    const PixelcadeIndex unset = PixelcadeIndex::Scan({});
    CHECK(unset.GetState() == PixelcadeIndex::State::NotSet);
    CHECK_FALSE(unset.Ready());
    CHECK(unset.StateText() == "the Pixelcade marquees folder is not set");
    CHECK(PixelcadeMatcher::Match(unset, "snes", "a.sfc", "a").kind == PixelcadeMatch::Kind::None);

    TestFolder folder("PixelcadeIndexMissing");
    const PixelcadeIndex missing = PixelcadeIndex::Scan(folder.Path() / "nothing here");
    CHECK(missing.GetState() == PixelcadeIndex::State::FolderMissing);
    CHECK(missing.StateText().find("does not exist") != std::string::npos);
    CHECK(missing.StateText().find("nothing here") != std::string::npos);
    CHECK(PixelcadeMatcher::Match(missing, "snes", "a.sfc", "a").kind == PixelcadeMatch::Kind::None);

    // A file where the folder should be.
    Touch(folder.Path() / "afile");
    CHECK(PixelcadeIndex::Scan(folder.Path() / "afile").GetState() == PixelcadeIndex::State::FolderMissing);
    // An empty folder is ready, with nothing in it.
    fs::create_directories(folder.Path() / "empty");
    const PixelcadeIndex empty = PixelcadeIndex::Scan(folder.Path() / "empty");
    CHECK(empty.Ready());
    CHECK(empty.FileCount() == 0);
}

TEST_CASE("The configured path is relative to the project folder unless it is absolute")
{
    CHECK(PixelcadeIndex::ResolveFolder("", "D:/Example/project").empty());
    CHECK(PixelcadeIndex::ResolveFolder("Marquees", "D:/Example/project").generic_string() == "D:/Example/project/Marquees");
    CHECK(PixelcadeIndex::ResolveFolder("D:/Example/share/pixelcade", "D:/Example/project").generic_string() == "D:/Example/share/pixelcade");
}

TEST_CASE("A match scores 1 for the exact ROM name, 0.95 for the same name normalised, else by the fuzzy score")
{
    Marquees m("PixelcadeMatcherScores", {"snes-Mystic Quest (USA).png", "snes-Mystic Quest.png", "snes-Sonic the Hedgehog.png", "snes-Return of Mystic Quest.png",
                                           "snes-Zeta Quest.png", "nes-Totally Different.png"});
    SUBCASE("the exact ROM name")
    {
        const PixelcadeMatch match = m.Match("snes", "./Mystic Quest (USA).sfc", "Mystic Quest");
        CHECK(match.kind == PixelcadeMatch::Kind::Confident);
        CHECK(match.score == doctest::Approx(1.0));
        CHECK(match.fileName == "snes-Mystic Quest (USA).png");
        CHECK(match.file == m.folder.Path() / "snes-Mystic Quest (USA).png");
    }
    SUBCASE("the same name once normalised, by the ROM name or by the title")
    {
        const PixelcadeMatch byRom = m.Match("snes", "./Zeta Quest (Europe) (Rev 1).zip", "Something else entirely");
        CHECK(byRom.kind == PixelcadeMatch::Kind::Confident);
        CHECK(byRom.score == doctest::Approx(0.95));
        CHECK(byRom.fileName == "snes-Zeta Quest.png");
        const PixelcadeMatch byTitle = m.Match("snes", "./zq.sfc", "Zeta Quest [!]");
        CHECK(byTitle.score == doctest::Approx(0.95));
        CHECK(byTitle.fileName == "snes-Zeta Quest.png");
    }
    SUBCASE("a name that starts the file name, or is inside it, is questionable: it may be another game")
    {
        const PixelcadeMatch starts = m.Match("snes", "./Sonic.sfc", "Sonic");
        CHECK(starts.kind == PixelcadeMatch::Kind::Questionable);
        CHECK(starts.score == doctest::Approx(0.70 + 0.14 * 5.0 / 18.0));
        CHECK(starts.fileName == "snes-Sonic the Hedgehog.png");
        const PixelcadeMatch questionable = m.Match("snes", "./Hedgehog.sfc", "Hedgehog");
        CHECK(questionable.kind == PixelcadeMatch::Kind::Questionable);
        CHECK(questionable.score == doctest::Approx(0.65 + 0.15 * 8.0 / 18.0));
        CHECK(questionable.fileName == "snes-Sonic the Hedgehog.png");
    }
    SUBCASE("the best of the ROM name and the title counts")
    {
        const PixelcadeMatch match = m.Match("snes", "./xyz.sfc", "Zeta Quest");
        CHECK(match.kind == PixelcadeMatch::Kind::Confident);
        CHECK(m.Match("snes", "./xyz.sfc", "Sonic").kind == PixelcadeMatch::Kind::Questionable);
    }
    SUBCASE("nothing close is no match, and another system's files are not looked at")
    {
        CHECK(m.Match("snes", "./Totally Different.sfc", "Totally Different").kind == PixelcadeMatch::Kind::None);
        CHECK(m.Match("nes", "./Totally Different.nes", "Totally Different").kind == PixelcadeMatch::Kind::Confident);
        CHECK(m.Match("snes", "./Unknown Game.sfc", "Unknown Game").kind == PixelcadeMatch::Kind::None);
        CHECK(m.Match("snes", "", "").kind == PixelcadeMatch::Kind::None);
    }
    SUBCASE("a system without a Pixelcade id or without files has no match")
    {
        CHECK(m.Match("", "./Mystic Quest.sfc", "Mystic Quest").kind == PixelcadeMatch::Kind::None);
        CHECK(m.Match("gba", "./Mystic Quest.gba", "Mystic Quest").kind == PixelcadeMatch::Kind::None);
    }
    SUBCASE("the system id is matched in any case")
    {
        CHECK(m.Match("SNES", "./Mystic Quest.sfc", "Mystic Quest").kind == PixelcadeMatch::Kind::Confident);
    }
}

TEST_CASE("Equal scores go to the shorter file name, then to the alphabetically first")
{
    Marquees m("PixelcadeMatcherTies", {"snes-Zeta Quest.png", "snes-Zeta Quest.jpg", "snes-Zeta Quest.jpeg", "snes-Quest Beta.png", "snes-Quest Zeta.png"});
    const PixelcadeMatch exact = m.Match("snes", "./Zeta Quest.sfc", "Zeta Quest");
    CHECK(exact.score == doctest::Approx(1.0));
    // .jpg and .png have the same length: alphabetical; .jpeg is longer.
    CHECK(exact.fileName == "snes-Zeta Quest.jpg");
    // Two files of the same length that both contain the word "quest" the same way.
    const PixelcadeMatch tie = m.Match("snes", "./Quest.sfc", "Quest");
    CHECK(tie.kind == PixelcadeMatch::Kind::Questionable);
    CHECK(tie.fileName == "snes-Quest Beta.png");
}

TEST_CASE("The word index finds exactly what a search of every file would")
{
    // Made-up names from a small vocabulary, so that many files share words and many scores tie.
    const std::vector<std::string> vocabulary = {"alpha", "beta", "gamma", "delta", "quest", "dragon", "knight", "star", "the", "of", "ii", "return"};
    std::vector<std::string> names;
    unsigned state = 12345;
    const auto next = [&state]() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    std::vector<std::string> romParts;
    for (int i = 0; i < 400; ++i)
    {
        std::string rom;
        const int words = 1 + static_cast<int>(next() % 4);
        for (int w = 0; w < words; ++w)
            rom += (w == 0 ? "" : " ") + vocabulary[next() % vocabulary.size()];
        if (next() % 5 == 0)
            rom += " (USA)";
        romParts.push_back(rom);
        names.push_back("snes-" + rom + (next() % 3 == 0 ? ".jpg" : ".png"));
    }
    Marquees m("PixelcadeMatcherEquivalence", names);
    const PixelcadeSystemFiles* system = m.index.Find("snes");
    REQUIRE(system != nullptr);

    int compared = 0;
    int confident = 0;
    int questionable = 0;
    for (int i = 0; i < 300; ++i)
    {
        std::string title;
        const int words = 1 + static_cast<int>(next() % 3);
        for (int w = 0; w < words; ++w)
            title += (w == 0 ? "" : " ") + vocabulary[next() % vocabulary.size()];
        const std::string rom = "./" + title + ".sfc";
        const PixelcadeMatch fast = m.Match("snes", rom, title);

        // The same rules over every file.
        double bestScore = 0.0;
        const PixelcadeFile* best = nullptr;
        const std::string normalized = PixelcadeNames::Normalize(title);
        for (const PixelcadeFile& file : system->files)
        {
            double score;
            if (file.rom == title)
                score = 1.0;
            else if (file.normalized == normalized)
                score = 0.95;
            else
                score = PixelcadeNames::FuzzyScore(normalized, file.normalized);
            if (score < PixelcadeMatcher::QuestionableMin)
                continue;
            if (best == nullptr || score > bestScore || (score == bestScore && file.fileName.size() < best->fileName.size()))
            {
                best = &file;
                bestScore = score;
            }
        }
        if (best == nullptr)
        {
            CHECK(fast.kind == PixelcadeMatch::Kind::None);
        }
        else
        {
            CHECK_MESSAGE(fast.fileName == best->fileName, "title '" << title << "': " << fast.fileName << " instead of " << best->fileName);
            CHECK(fast.score == doctest::Approx(bestScore));
            (bestScore >= PixelcadeMatcher::ConfidentMin ? confident : questionable) += 1;
        }
        ++compared;
    }
    CHECK(compared == 300);
    // The vocabulary is small enough that both kinds of match occur.
    CHECK(confident > 10);
    CHECK(questionable > 10);
}
