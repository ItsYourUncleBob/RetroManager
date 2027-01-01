// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "Bios/ArcadeLists.h"
#include "Bios/MameDependencyReader.h"
#include "Data/Games/GamesConfig.h"
#include "Export/ExportService.h"
#include "Support/TestExportProject.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace fs = std::filesystem;

namespace
{

constexpr std::int64_t BaseTime = 1700000000;

// A made-up list in the shape of FBNeo's DAT: <game> entries with romof, one with cloneof alone, and a <machine>. "hackx" is a set MAME does
// not know; "shared" is a set both know, with another parent in each.
const std::string FbneoDat = R"(<?xml version="1.0"?>
<!DOCTYPE datafile PUBLIC "-//FB Alpha//DTD ROM Management Datafile//EN" "http://www.logiqx.com/Dats/datafile.dtd">
<datafile>
	<header><name>Made up</name></header>
	<game name="neogeo" isbios="yes"><rom name="n.rom" size="1" crc="00000004"/></game>
	<game name="parentf"><rom name="p.rom" size="1" crc="00000001"/></game>
	<game name="hackx" cloneof="parentf"><rom name="h.rom" size="1" crc="00000002"/></game>
	<machine name="hackslug" cloneof="mslug" romof="mslug"><rom name="s.rom" size="1" crc="00000003"/></machine>
	<game name="shared" cloneof="parentf" romof="parentf"><rom name="a.rom" size="1" crc="00000007"/></game>
</datafile>
)";

const std::string MameXml = R"(<?xml version="1.0"?>
<mame build="made up">
	<machine name="neogeo" isbios="yes"><rom name="n.rom" size="1" crc="00000004"/></machine>
	<machine name="mslug" romof="neogeo"><rom name="m.rom" size="1" crc="00000005"/></machine>
	<machine name="parentm"><rom name="q.rom" size="1" crc="00000008"/></machine>
	<machine name="shared" cloneof="parentm" romof="parentm"><rom name="a.rom" size="1" crc="00000007"/></machine>
	<machine name="mclone" cloneof="parentm" romof="parentm"><rom name="c.rom" size="1" crc="00000009"/></machine>
</mame>
)";

TestListEntry Entry(const std::string& file, const std::string& name)
{
    TestListEntry entry;
    entry.path = "./" + file;
    entry.name = name;
    return entry;
}

std::size_t Count(const ExportRunPlan& plan, const std::string& part)
{
    std::size_t count = 0;
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.Text().find(part) != std::string::npos)
            ++count;
    }
    return count;
}

bool HasItem(const ExportRunPlan& plan, const std::string& path)
{
    return std::any_of(plan.items.begin(), plan.items.end(), [&path](const ExportRunPlanItem& item) { return item.path == path; });
}

// fbneo, neogeo and mame systems. The parent sets are in the ROM source's system folders and are not listed as games.
struct Scenario
{
    Scenario(const std::string& name, bool fbneoSetting, bool mameSetting) : t(name)
    {
        t.AddFolderSource("main");
        const fs::path root = t.Project().FilesRoot() / "main";
        TestImportProject::WriteGameList(root, "fbneo", {Entry("hackx.zip", "Example Hack"), Entry("shared.zip", "Example Shared"), Entry("strange.zip", "Example Strange")});
        TestImportProject::WriteGameList(root, "neogeo", {Entry("hackslug.zip", "Example Slug Hack")});
        TestImportProject::WriteGameList(root, "mame", {Entry("mclone.zip", "Example Clone")});
        for (const char* file : {"fbneo/hackx.zip", "fbneo/shared.zip", "fbneo/strange.zip", "fbneo/parentf.zip", "fbneo/parentm.zip", "neogeo/hackslug.zip", "neogeo/mslug.zip",
                                 "neogeo/neogeo.zip", "mame/mclone.zip", "mame/parentm.zip"})
        {
            const std::string path = file;
            const std::size_t slash = path.find('/');
            t.WriteSourceFile("main", path.substr(0, slash), path.substr(slash + 1), path, BaseTime);
        }
        for (const char* system : {"fbneo", "neogeo", "mame"})
            t.Project().AddSystem(system);
        TestImportProject::WriteFile(t.Project().Root() / "fbneo.dat", FbneoDat);
        TestImportProject::WriteFile(t.Project().Root() / "mame.xml", MameXml);
        MameDependencyReader::ClearCache();
        // The settings are relative to the project folder.
        Set(fbneoSetting ? "fbneo.dat" : "", mameSetting ? "mame.xml" : "");
    }

    ~Scenario() { MameDependencyReader::ClearCache(); }

    void Set(const std::string& fbneo, const std::string& mame)
    {
        for (GDObject* object : t.Project().Document().Root()->Subtree())
        {
            if (auto* config = dynamic_cast<GamesConfig*>(object))
            {
                config->SetFbneoListPath(fbneo);
                config->SetMameListXmlPath(mame);
            }
        }
    }

    ExportRunPlan Plan()
    {
        // The parents the import took for games are not exported by themselves, so that a copy of one is a dependency's.
        for (const char* system : {"fbneo", "neogeo", "mame"})
        {
            for (const auto& child : t.Project().System(system)->Children())
            {
                auto* game = dynamic_cast<RetroGame*>(child.get());
                if (game != nullptr && !game->RomPath().empty() && (game->RomPath().find("parent") != std::string::npos || game->RomPath() == "./mslug.zip" || game->RomPath() == "./neogeo.zip"))
                    game->SetIsIncluded(false);
            }
        }
        if (dest == nullptr)
            dest = t.AddDestination("a");
        return t.Plan(dest);
    }

    TestExportProject t;
    Destination* dest = nullptr;
};

} // namespace

TEST_CASE("FBNeo list: <game> and <machine> entries are read, and cloneof names the parent where romof is missing")
{
    const auto read = MameDependencyReader::ReadText(FbneoDat);
    REQUIRE(read.has_value());
    CHECK(read->Closure("hackx", false) == std::vector<std::string>{"parentf"});
    CHECK(read->Closure("hackslug", false) == std::vector<std::string>{"mslug"});
    REQUIRE(read->Find("neogeo") != nullptr);
    CHECK(read->Find("neogeo")->isBios);
}

TEST_CASE("Arcade lists: fbneo and neogeo ask FBNeo's list first at every step, then MAME's; mame asks MAME's only")
{
    ArcadeLists lists;
    lists.mame = std::make_shared<const MameDependencies>(*MameDependencyReader::ReadText(MameXml));
    lists.fbneo = std::make_shared<const MameDependencies>(*MameDependencyReader::ReadText(FbneoDat));
    CHECK(lists.Closure("fbneo", "shared", false) == std::vector<std::string>{"parentf"});
    CHECK(lists.Closure("mame", "shared", false) == std::vector<std::string>{"parentm"});
    // FBNeo names mslug as the parent; only MAME knows mslug's own.
    CHECK(lists.Closure("neogeo", "hackslug", false) == std::vector<std::string>{"mslug", "neogeo"});
    CHECK(lists.Closure("fbneo", "mclone", false) == std::vector<std::string>{"parentm"});
    CHECK(lists.Closure("mame", "hackx", false).empty());
    CHECK(lists.Find("mame", "hackx") == nullptr);

    lists.mame.reset();
    CHECK(lists.Has("neogeo"));
    CHECK_FALSE(lists.Has("mame"));
    CHECK(lists.Closure("neogeo", "hackslug", false) == std::vector<std::string>{"mslug"});
}

TEST_CASE("FBNeo list: the export copies the parents it names, and one note names the sets no list knows")
{
    Scenario s("FbneoBoth", true, true);
    s.t.ImportAll();
    const ExportRunPlan plan = s.Plan();
    CHECK(HasItem(plan, "bios/fbneo/parentf.zip"));
    CHECK(HasItem(plan, "bios/fbneo/mslug.zip"));
    CHECK(HasItem(plan, "bios/fbneo/neogeo.zip"));
    CHECK(HasItem(plan, "bios/mame/parentm.zip"));
    CHECK_FALSE(HasItem(plan, "bios/fbneo/parentm.zip"));
    CHECK(Count(plan, "not set") == 0);
    // A list without device references is nothing to say of FBNeo's; the made-up MAME list has none either, and that is still said.
    CHECK(Count(plan, "FBNeo list:") == 0);
    CHECK(Count(plan, "MAME list:") == 1);
    CHECK(Count(plan, "are in no arcade list") == 1);
    CHECK(Count(plan, "fbneo: 1 set(s) of included games are in no arcade list") == 1);
    CHECK(Count(plan, "(first: strange)") == 1);
    for (const ExportProblem& problem : plan.problems)
    {
        if (problem.message.find("no arcade list") != std::string::npos)
            CHECK(problem.kind == ExportProblemKind::Note);
    }
    CHECK_FALSE(ExportService::Execute(plan).failed);
}

TEST_CASE("FBNeo list alone: fbneo and neogeo work, mame gets its warning; without it nothing is new")
{
    Scenario only("FbneoOnly", true, false);
    only.t.ImportAll();
    const ExportRunPlan plan = only.Plan();
    CHECK(HasItem(plan, "bios/fbneo/parentf.zip"));
    CHECK(HasItem(plan, "bios/fbneo/mslug.zip"));
    CHECK_FALSE(HasItem(plan, "bios/mame/parentm.zip"));
    CHECK(Count(plan, "MameListXmlPath is not set in the Games Config, so mame games are exported without") == 1);

    Scenario mame("FbneoNone", false, true);
    mame.t.ImportAll();
    const ExportRunPlan old = mame.Plan();
    CHECK_FALSE(HasItem(old, "bios/fbneo/parentf.zip"));
    CHECK(HasItem(old, "bios/fbneo/parentm.zip"));
    CHECK(Count(old, "no arcade list") == 0);
    CHECK(Count(old, "FBNeo") == 0);
}

TEST_CASE("FBNeo list that cannot be read is one problem, and the MAME list still serves")
{
    Scenario s("FbneoBroken", true, true);
    s.t.ImportAll();
    s.Set("missing.dat", "mame.xml");
    const ExportRunPlan plan = s.Plan();
    CHECK(Count(plan, "the FBNeo list") == 1);
    CHECK(Count(plan, "looked up in the MAME list only") == 1);
    CHECK(HasItem(plan, "bios/fbneo/parentm.zip"));
    CHECK(HasItem(plan, "bios/mame/parentm.zip"));

    s.Set("missing.dat", "");
    const ExportRunPlan alone = s.Plan();
    CHECK(Count(alone, "fbneo and neogeo games are exported without their parent and BIOS sets") == 1);
    CHECK(Count(alone, "so mame games are exported without") == 1);
}

TEST_CASE("FBNeo list: import tells BIOS and parent sets from games in fbneo and neogeo")
{
    const auto games = [](Scenario& s, const char* system) {
        std::vector<std::string> names;
        for (const auto& child : s.t.Project().System(system)->Children())
        {
            if (const auto* game = dynamic_cast<const RetroGame*>(child.get()))
                names.push_back(game->RomPath());
        }
        std::sort(names.begin(), names.end());
        return names;
    };
    // The scanned files that no list names as games: the neogeo BIOS set, and mslug, which a listed hack needs.
    Scenario with("FbneoImport", true, false);
    with.t.ImportAll();
    CHECK(games(with, "neogeo") == std::vector<std::string>{"./hackslug.zip"});
    CHECK(games(with, "fbneo") == std::vector<std::string>{"./hackx.zip", "./parentm.zip", "./shared.zip", "./strange.zip"});

    Scenario without("FbneoImportNone", false, false);
    without.t.ImportAll();
    CHECK(games(without, "neogeo") == std::vector<std::string>{"./hackslug.zip", "./mslug.zip", "./neogeo.zip"});
}
