// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Export/RomArtifacts.h"
#include "Sources/ShareFolder.h"
#include "Support/TestFolder.h"
#include "Support/TestImportProject.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A folder "<root>/roms/<system>" with files, a source over it and a tree of the system's folder.
class Fixture
{
public:
    Fixture(const std::string& name, const std::string& system) : m_folder(name), m_system(system) {}

    void Write(const std::string& relative, const std::string& text = "made-up")
    {
        TestImportProject::WriteFile(m_folder.Path() / "roms" / m_system / relative, text);
    }

    RomArtifactSet Collect(const std::string& romPath)
    {
        auto opened = ShareFolder::Open(m_folder.Path());
        REQUIRE(opened.has_value());
        m_source = std::move(*opened);
        auto tree = MemFileTree::Build(*m_source, m_source->SystemDirectory(m_system));
        REQUIRE(tree.has_value());
        return RomArtifacts::Collect(m_system, romPath, *m_source, *tree);
    }

private:
    TestFolder m_folder;
    std::string m_system;
    std::unique_ptr<ShareFolder> m_source;
};

std::vector<std::string> Paths(const RomArtifactSet& set)
{
    std::vector<std::string> paths;
    for (const RomArtifact& artifact : set.artifacts)
        paths.push_back((artifact.isDirectory ? "dir:" : "") + artifact.path);
    return paths;
}

bool Has(const RomArtifactSet& set, const std::string& entry)
{
    const std::vector<std::string> paths = Paths(set);
    return std::find(paths.begin(), paths.end(), entry) != paths.end();
}

} // namespace

TEST_CASE("a plain ROM is the file, and a sibling folder named like it when there is one")
{
    Fixture fixture("ArtifactsPlain", "snes");
    fixture.Write("Example Quest.sfc");
    CHECK(Paths(fixture.Collect("./Example Quest.sfc")) == std::vector<std::string>{"Example Quest.sfc"});
    fixture.Write("Example Quest/extra.dat");
    const RomArtifactSet set = fixture.Collect("./Example Quest.sfc");
    CHECK(set.found);
    CHECK(set.primaryPath == "Example Quest.sfc");
    CHECK(Paths(set) == std::vector<std::string>{"Example Quest.sfc", "dir:Example Quest"});
    CHECK(!fixture.Collect("./Missing.sfc").found);
    CHECK(!fixture.Collect("").found);
    CHECK(!fixture.Collect("../x.sfc").found);
}

TEST_CASE("an m3u brings its discs; a disc in another folder brings that folder")
{
    Fixture fixture("ArtifactsM3u", "ps2");
    fixture.Write("Example Saga.m3u", "Example Saga (Disc 1).chd\r\n# a comment\r\nDiscs/Example Saga (Disc 2).chd\r\nMissing Disc.chd\r\n../escape.chd\r\n");
    fixture.Write("Example Saga (Disc 1).chd");
    fixture.Write("Discs/Example Saga (Disc 2).chd");
    fixture.Write("Discs/Example Saga (Disc 2).sbi");
    const RomArtifactSet set = fixture.Collect("./Example Saga.m3u");
    REQUIRE(set.found);
    CHECK(Has(set, "Example Saga.m3u"));
    CHECK(Has(set, "Example Saga (Disc 1).chd"));
    CHECK(Has(set, "dir:Discs"));
    CHECK(!Has(set, "Missing Disc.chd"));
    CHECK(set.notes.size() == 2);
}

TEST_CASE("a cue sheet brings its tracks and a gdi its tracks")
{
    Fixture fixture("ArtifactsCue", "ps2");
    fixture.Write("Game.cue", "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\nFILE \"Game (Track 2).bin\" BINARY\nFILE \"Absent.bin\" BINARY\n");
    fixture.Write("Game (Track 1).bin");
    fixture.Write("Game (Track 2).bin");
    const RomArtifactSet set = fixture.Collect("./Game.cue");
    CHECK(Paths(set) == std::vector<std::string>{"Game.cue", "Game (Track 1).bin", "Game (Track 2).bin"});
    CHECK(set.notes.size() == 1);

    Fixture dreamcast("ArtifactsGdi", "dreamcast");
    dreamcast.Write("Quest/disc.gdi", "2\n1 0 4 2352 \"track01.bin\" 0\n2 756 0 2352 track02.raw 0\n");
    dreamcast.Write("Quest/track01.bin");
    dreamcast.Write("Quest/track02.raw");
    const RomArtifactSet gdi = dreamcast.Collect("./Quest/disc.gdi");
    CHECK(Paths(gdi) == std::vector<std::string>{"Quest/disc.gdi", "Quest/track01.bin", "Quest/track02.raw"});
}

TEST_CASE("daphne takes its folder and its companion zip; scummvm takes the game's folder")
{
    Fixture daphne("ArtifactsDaphne", "daphne");
    daphne.Write("example.daphne/frame.m2v");
    daphne.Write("roms/example.zip");
    const RomArtifactSet d = daphne.Collect("./example.daphne");
    REQUIRE(d.found);
    CHECK(Paths(d) == std::vector<std::string>{"dir:example.daphne", "roms/example.zip"});

    Fixture scummvm("ArtifactsScumm", "scummvm");
    scummvm.Write("Example Adventure/example.scummvm");
    scummvm.Write("Example Adventure/data.001");
    const RomArtifactSet s = scummvm.Collect("./Example Adventure/example.scummvm");
    CHECK(s.primaryPath == "Example Adventure/example.scummvm");
    CHECK(Paths(s) == std::vector<std::string>{"dir:Example Adventure"});
    scummvm.Write("Lone.scummvm");
    CHECK(Paths(scummvm.Collect("./Lone.scummvm")) == std::vector<std::string>{"Lone.scummvm"});
}

TEST_CASE("a folder game is copied whole")
{
    Fixture fixture("ArtifactsFolderGame", "ps3");
    fixture.Write("Example Game.ps3/PS3_GAME/USRDIR/EBOOT.BIN");
    const RomArtifactSet set = fixture.Collect("./Example Game.ps3");
    CHECK(set.found);
    CHECK(Paths(set) == std::vector<std::string>{"dir:Example Game.ps3"});
}
