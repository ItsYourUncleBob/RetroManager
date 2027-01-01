// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

#include "BlockHasher.h"
#include "GameLists/GameListEntryAppender.h"
#include "ImageTool/ImageToolArguments.h"
#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolRunner.h"
#include "ImageTool/MergeOfficialList.h"
#include "ImageTool/MergePlanFile.h"
#include "ImageTool/MergeTargets.h"
#include "ImageTool/MergeTitleIndex.h"
#include "Path.h"
#include "StringUtil.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestImageFixture.h"
#include "Support/TestShareTree.h"
#include "Support/TestToolRun.h"
#include "Support/TestZipWriter.h"
#include "Systems/EmbeddedSystemTable.h"

using namespace RetroManager;
using namespace RetroManagerTests;
namespace fs = std::filesystem;

namespace
{

using Bytes = std::vector<std::byte>;

std::string Path8(const fs::path& path)
{
    return GenericData::Path::ToNativeUtf8(path);
}

std::string ReadText(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

void WriteText(const fs::path& file, const std::string& text)
{
    fs::create_directories(file.parent_path());
    std::ofstream stream(file, std::ios::binary);
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void WriteBytes(const fs::path& file, const Bytes& bytes)
{
    WriteText(file, TestBytes::ToText(bytes));
}

GenericData::HashResult Hashes(const Bytes& bytes)
{
    GenericData::BlockHasher hasher;
    hasher.Update(bytes);
    return hasher.Result();
}

std::string Md5(const Bytes& bytes)
{
    return GenericData::StringUtil::ToUpperAscii(Hashes(bytes).md5);
}

// Every file and folder below `root` with the bytes of the files.
std::map<std::string, std::string> Snapshot(const fs::path& root)
{
    std::map<std::string, std::string> all;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(root))
        all[GenericData::Path::ToUtf8(entry.path().lexically_relative(root))] = entry.is_directory() ? "<dir>" : ReadText(entry.path());
    return all;
}

// <game name="..."> with one <rom> per file.
std::string DatEntryText(const std::string& name, const std::vector<Bytes>& files)
{
    std::string text = "<game name=\"" + name + "\"><description>" + name + "</description>";
    for (std::size_t i = 0; i < files.size(); ++i)
    {
        const GenericData::HashResult hashes = Hashes(files[i]);
        text += "<rom name=\"" + name + std::to_string(i) + "\" size=\"" + std::to_string(hashes.size) + "\" crc=\"" + hashes.crc32 + "\" md5=\""
                + hashes.md5 + "\" sha1=\"" + hashes.sha1 + "\"/>";
    }
    return text + "</game>\n";
}

std::string Dat(const std::string& entries)
{
    return "<?xml version=\"1.0\"?>\n<datafile><header><name>Made up</name></header>\n" + entries + "</datafile>\n";
}

std::string CloneText(const std::string& name, const std::string& parent, const Bytes& file)
{
    std::string text = DatEntryText(name, {file});
    return text.replace(0, std::string("<game ").size(), "<game cloneof=\"" + parent + "\" ");
}

std::string Game(const std::string& path, const std::string& name, const std::string& description = "made up")
{
    return "\t<game>\n\t\t<path>" + path + "</path>\n\t\t<name>" + name + "</name>\n\t\t<desc>" + description + "</desc>\n\t</game>\n";
}

const Bytes Alpha = TestBytes::Pattern(2000, 1);
const Bytes BetaInside = TestBytes::Pattern(3000, 2);
const Bytes Gamma = TestBytes::Pattern(1000, 3);
const Bytes Delta = TestBytes::Pattern(1100, 4);
const Bytes Hack = TestBytes::Pattern(1200, 5);
const Bytes HaveIt = TestBytes::Pattern(1300, 6);
const Bytes Known = TestBytes::Pattern(1400, 7);
const Bytes Europe = TestBytes::Pattern(1500, 8);
const Bytes Comma = TestBytes::Pattern(1600, 9);
const Bytes Track1 = TestBytes::Pattern(5000, 10);
const Bytes Track2 = TestBytes::Pattern(5001, 11);
const Bytes Disk = TestBytes::Pattern(900, 12);
const Bytes Story = TestBytes::Pattern(700, 13);

const std::string Cue1 = "FILE \"Disc Game (USA) (Disc 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n";
const std::string Cue2 = "FILE \"Disc Game (USA) (Disc 2).bin\" BINARY\n  TRACK 01 MODE2/2352\n";
const std::string Playlist = "Disc Game (USA) (Disc 1).cue\nDisc Game (USA) (Disc 2).cue\n";

// A made-up image: games of a console, a disc game, a home computer, ScummVM and what is left out.
TestShareTree ImageTree(const Bytes& alpha = Alpha)
{
    TestShareTree tree;
    const auto text = [&tree](const std::string& path, const std::string& content) { tree.AddFile(path, TestBytes::FromText(content)); };
    text("/roms/snes/gamelist.xml", "<?xml version=\"1.0\"?>\n<gameList>\n" + Game("./Alpha Quest (USA).sfc", "Alpha Quest (image name)")
                                        + Game("./manual.txt", "Manual") + Game("./Gone.sfc", "Gone") + "</gameList>\n");
    tree.AddFile("/roms/snes/Alpha Quest (USA).sfc", alpha);
    tree.AddFile("/roms/snes/Alpha Quest (Europe).sfc", Europe);
    tree.AddFile("/roms/snes/Beta Racer (USA).zip", TestZipWriter::SingleEntry("Beta Racer (USA).sfc", BetaInside, true));
    tree.AddFile("/roms/snes/Gamma (USA).sfc", Gamma);
    tree.AddFile("/roms/snes/Delta (USA).7z", Delta);
    tree.AddFile("/roms/snes/Hack.sfc", Hack);
    tree.AddFile("/roms/snes/Have It (Renamed).sfc", HaveIt);
    tree.AddFile("/roms/snes/Known Title (Japan).sfc", Known);
    tree.AddFile("/roms/snes/Caf\xC3\xA9, the Game.sfc", Comma);
    text("/roms/snes/manual.txt", "read me");
    tree.AddFile("/roms/snes/media/images/x.sfc", Gamma);

    text("/roms/psx/Disc Game (USA).m3u", Playlist);
    text("/roms/psx/Disc Game (USA) (Disc 1).cue", Cue1);
    text("/roms/psx/Disc Game (USA) (Disc 2).cue", Cue2);
    tree.AddFile("/roms/psx/Disc Game (USA) (Disc 1).bin", Track1);
    tree.AddFile("/roms/psx/Disc Game (USA) (Disc 2).bin", Track2);
    text("/roms/psx/Broken.cue", "FILE \"Broken.bin\" BINARY\n");

    text("/roms/c64/gamelist.xml", "<gameList>\n" + Game("./listed.d64", "Listed \"Game\"") + Game("./Side Game (Disk 1).d64", "Side Game")
                                       + Game("./Side Game (Disk 2).d64", "Side Game") + "</gameList>\n");
    tree.AddFile("/roms/c64/listed.d64", Disk);
    tree.AddFile("/roms/c64/unlisted.d64", Hack);
    tree.AddFile("/roms/c64/Side Game (Disk 1).d64", Gamma);
    tree.AddFile("/roms/c64/Side Game (Disk 2).d64", Delta);

    text("/roms/scummvm/gamelist.xml", "<gameList>\n" + Game("./Story/story.scummvm", "A Story") + "</gameList>\n");
    text("/roms/scummvm/Story/story.scummvm", "story");
    tree.AddFile("/roms/scummvm/Story/data/room.001", Story);
    text("/roms/scummvm/Lonely.scummvm", "lonely");

    tree.AddFile("/roms/mame/set.zip", Hack);
    tree.AddFile("/roms/daphne/game.daphne/game.txt", Hack);
    tree.AddFile("/roms/notasystem/x.bin", Hack);
    tree.AddFile("/roms/nes/Elsewhere.nes", Hack);
    return tree;
}

const std::string CollectionList = "\xEF\xBB\xBF<?xml version=\"1.0\"?>\r\n<gameList>\r\n\t<game>\r\n\t\t<path>./Have It (USA).sfc</path>\r\n"
                                   "\t\t<name>Have It</name>\r\n\t\t<md5>"
                                   + Md5(HaveIt)
                                   + "</md5>\r\n\t</game>\r\n\t<game>\r\n\t\t<path>./Known Title (USA).sfc</path>\r\n\t\t<name>Known Title</name>\r\n"
                                     "\t</game>\r\n</gameList>\r\n";

struct MergeFixture
{
    explicit MergeFixture(const std::string& name) : image(name + "Image", 4096, ImageTree()), folder(name), collection(folder.Path() / "Collection")
    {
        WriteText(collection / "roms" / "snes" / "gamelist.xml", CollectionList);
        WriteBytes(collection / "roms" / "snes" / "Have It (USA).sfc", HaveIt);
        WriteText(collection / "roms" / "snes" / "Known Title (USA).sfc", "another");
        for (const char* system : {"psx", "c64", "scummvm", "mame", "daphne"})
            fs::create_directories(collection / "roms" / system);
        lists = folder.Path() / "Lists";
        WriteText(lists / "snes" / "made-up.dat",
                  Dat(DatEntryText("Alpha Quest (USA)", {Alpha}) + DatEntryText("Alpha Quest (Europe)", {Europe})
                      + DatEntryText("Beta Racer (USA)", {BetaInside}) + DatEntryText("Gamma (USA)", {Track1})
                      + DatEntryText("Delta (USA)", {Track2})));
        WriteText(lists / "psx" / "made-up.dat",
                  Dat(DatEntryText("Disc Game (USA) (Disc 1)", {TestBytes::FromText(Cue1), Track1})
                      + DatEntryText("Disc Game (USA) (Disc 2)", {TestBytes::FromText(Cue2), Track2})));
        plan = folder.Path() / "plan.csv";
    }

    TestToolResult Plan(std::vector<std::string> more = {}) const
    {
        std::vector<std::string> arguments = {"merge-plan", Path8(image.ImagePath()), Path8(collection), "--out", Path8(plan), "--lists", Path8(lists)};
        arguments.insert(arguments.end(), more.begin(), more.end());
        return TestToolRun::Run(arguments);
    }

    TestToolResult Apply(const fs::path& planFile, bool dryRun = false, const fs::path& imageFile = {}) const
    {
        std::vector<std::string> arguments = {"merge-apply", Path8(planFile), Path8(imageFile.empty() ? image.ImagePath() : imageFile), Path8(collection)};
        if (dryRun)
            arguments.push_back("--dry-run");
        return TestToolRun::Run(arguments);
    }

    std::vector<MergePlanRow> Rows() const
    {
        const auto rows = MergePlanFile::Read(plan);
        REQUIRE(rows.has_value());
        return *rows;
    }

    TestImageFixture image;
    TestFolder folder;
    fs::path collection;
    fs::path lists;
    fs::path plan;
};

MergePlanRow Row(const std::vector<MergePlanRow>& rows, const std::string& source)
{
    for (const MergePlanRow& row : rows)
    {
        if (row.source == source)
            return row;
    }
    FAIL("no row for " << source);
    return {};
}

void CheckRow(const std::vector<MergePlanRow>& rows, const std::string& source, const std::string& action, const std::string& reasonPart)
{
    const MergePlanRow row = Row(rows, source);
    INFO(source << ": " << row.action << ", " << row.reason);
    CHECK(row.action == action);
    CHECK(row.reason.find(reasonPart) != std::string::npos);
}

std::vector<fs::path> FilesLike(const fs::path& folder, const std::string& part)
{
    std::vector<fs::path> found;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder))
    {
        if (GenericData::Path::ToUtf8(entry.path().filename()).find(part) != std::string::npos)
            found.push_back(entry.path());
    }
    return found;
}

// Sets the cancel flag when a line with "copied" has been written.
class CancelAfterCopy : public std::stringbuf
{
public:
    explicit CancelAfterCopy(std::atomic<bool>& cancel) : m_cancel(cancel) {}

    int sync() override
    {
        if (str().find("\"copied\"") != std::string::npos)
            m_cancel.store(true);
        return 0;
    }

private:
    std::atomic<bool>& m_cancel;
};

} // namespace

TEST_CASE("ImageTool merge: the system table is built in")
{
    const auto table = EmbeddedSystemTable::Load();
    REQUIRE(table.has_value());
    const auto file = RetroSystemTable::Load(fs::path(RETRO_ASSETS_DIR) / "Data" / "Systems.json");
    REQUIRE(file.has_value());
    REQUIRE(table->Systems().size() == file->Systems().size());
    for (std::size_t i = 0; i < file->Systems().size(); ++i)
        CHECK(table->Systems()[i].cacheId == file->Systems()[i].cacheId);
}

TEST_CASE("ImageTool merge: arguments")
{
    const auto parse = [](std::vector<std::string> arguments) { return ImageToolArguments::Parse(arguments); };
    const auto plan = parse({"merge-plan", "a.img", "c", "--out", "p.csv", "--lists=l", "--system", "snes", "--system", "nes"});
    REQUIRE(plan.has_value());
    CHECK(plan->image == "a.img");
    CHECK(plan->collection == "c");
    CHECK(plan->plan == "p.csv");
    CHECK(plan->lists == "l");
    CHECK(plan->systems == std::vector<std::string>{"snes", "nes"});
    const auto apply = parse({"merge-apply", "p.csv", "a.img", "c", "--dry-run"});
    REQUIRE(apply.has_value());
    CHECK(apply->plan == "p.csv");
    CHECK(apply->image == "a.img");
    CHECK(apply->collection == "c");
    CHECK(apply->dryRun);

    CHECK_FALSE(parse({"merge-plan", "a.img", "c"}).has_value());
    CHECK_FALSE(parse({"merge-plan", "a.img", "--out", "p"}).has_value());
    CHECK_FALSE(parse({"merge-plan", "a.img", "c", "--out", "p", "--dry-run"}).has_value());
    CHECK_FALSE(parse({"merge-plan", "a.img", "c", "--out", "p", "--to", "x"}).has_value());
    CHECK_FALSE(parse({"merge-apply", "p.csv", "a.img"}).has_value());
    CHECK_FALSE(parse({"merge-apply", "p.csv", "a.img", "c", "--out", "q"}).has_value());
    CHECK_FALSE(parse({"list", "a.img", "--system", "snes"}).has_value());
    CHECK_FALSE(parse({"list", "a.img", "--dry-run"}).has_value());
}

TEST_CASE("ImageTool merge: titles, targets, plan files")
{
    CHECK(MergeTitleIndex::MediaTags("Game (USA) (Disc 2)") == "d2");
    CHECK(MergeTitleIndex::MediaTags("Game (Disk 1 of 2) (Side B)") == "d1 sb");
    CHECK(MergeTitleIndex::MediaTags("Game (CD2)") == "d2");
    CHECK(MergeTitleIndex::MediaTags("Game (USA) (Rev 1)").empty());
    MergeTitleIndex titles;
    titles.Add("Star Runner, The (USA) (Disc 1)", "Star Runner, The (USA) (Disc 1)", "one");
    CHECK(titles.Find("The Star Runner (Japan) (Disc 1)", "The Star Runner (Japan) (Disc 1)") == "one");
    CHECK(titles.Find("The Star Runner", "The Star Runner") == "one");
    CHECK_FALSE(titles.Find("The Star Runner (Disc 2)", "The Star Runner (Disc 2)").has_value());
    CHECK_FALSE(titles.Find("Star Runner 2", "Star Runner 2").has_value());
    CHECK_FALSE(titles.Find("Star Runner: Lost Fleet", "Star Runner - Lost Fleet").has_value());

    CHECK(MergeTargets::IsSafe("/roms/snes/a/b.sfc", "snes"));
    for (const char* target : {"/roms/snes/../x.sfc", "C:/x.sfc", "/x.sfc", "roms/snes/x.sfc", "/roms/nes/x.sfc", "/roms/snes", "/roms/snes/",
                               "/roms/snes//x", "/roms/snes/CON.sfc", "/roms/snes/nul", "/roms/snes/aux .txt", "/roms/snes/a\\..\\x",
                               "/roms/snes/c:x", "/roms/snes/dot."})
    {
        INFO(target);
        CHECK_FALSE(MergeTargets::IsSafe(target, "snes"));
    }

    MergePlanRow row;
    row.action = "add";
    row.system = "snes";
    row.source = "/roms/snes/a, \"b\" \xC3\xA9.sfc";
    row.name = "two\nlines";
    row.hash = "md5:00ff";
    const std::string text = MergePlanFile::Text(std::vector<MergePlanRow>{row});
    CHECK(text.starts_with("\xEF\xBB\xBF" "action,system,source,target,name,size,hash,reason,matched\r\n"));
    const auto read = MergePlanFile::Parse(text);
    REQUIRE(read.has_value());
    REQUIRE(read->size() == 1);
    CHECK(read->front().source == row.source);
    CHECK(read->front().name == row.name);
    // Saved by a spreadsheet with another separator and the columns moved.
    const auto other = MergePlanFile::Parse("system;action;source;target;name;size;hash;reason;matched;mine\nsnes;add;s;t;n;1;;r;m;x\n");
    REQUIRE(other.has_value());
    CHECK(other->front().action == "add");
    CHECK(other->front().system == "snes");
    CHECK_FALSE(MergePlanFile::Parse("action,system\nadd,snes\n").has_value());
    CHECK_FALSE(MergePlanFile::Parse("action,\xE9\n").has_value());
}

TEST_CASE("ImageTool merge: adding entries to a game list")
{
    const std::vector<GameListNewEntry> entries = {{"./New & Game.sfc", "New <Game>", "0A0B0C0D", ""}};
    const std::string before = "\xEF\xBB\xBF<gameList>\r\n  <game>\r\n    <path>./a.sfc</path>\r\n  </game>\r\n</gameList>\r\n";
    const auto after = GameListEntryAppender::Append(before, entries);
    REQUIRE(after.has_value());
    CHECK(*after == "\xEF\xBB\xBF<gameList>\r\n  <game>\r\n    <path>./a.sfc</path>\r\n  </game>\r\n  <game>\r\n    <path>./New &amp; Game.sfc</path>\r\n"
                    "    <name>New &lt;Game&gt;</name>\r\n    <crc32>0A0B0C0D</crc32>\r\n  </game>\r\n</gameList>\r\n");
    CHECK(*GameListEntryAppender::Append("<gameList></gameList>", entries)
          == "<gameList><game><path>./New &amp; Game.sfc</path><name>New &lt;Game&gt;</name><crc32>0A0B0C0D</crc32></game></gameList>");
    CHECK(GameListEntryAppender::Append("<gameList />\n", entries).has_value());
    CHECK(GameListEntryAppender::Append("<gameList>\n</gameList>\n", entries)->find("<gameList>\n\t<game>\n\t\t<path>") == 0);
    CHECK_FALSE(GameListEntryAppender::Append("<gameList><game></gameList>", entries).has_value());
    CHECK_FALSE(GameListEntryAppender::Append("<gameList>\xE9</gameList>", entries).has_value());

    const auto missing = GameListEntryAppender::NotListed("<gameList><folder><path>.\\new &amp; game.sfc</path></folder></gameList>", entries);
    REQUIRE(missing.has_value());
    CHECK(missing->empty());
}

TEST_CASE("ImageTool merge: the plan has every action and reason and changes nothing")
{
    MergeFixture fixture("MergePlan");
    const auto before = Snapshot(fixture.collection);
    const TestToolResult result = fixture.Plan();
    INFO(result.out);
    CHECK(result.code == 0);
    CHECK(result.allJson);
    CHECK(Snapshot(fixture.collection) == before);
    CHECK(ReadText(fixture.plan).starts_with("\xEF\xBB\xBF"));
    const std::vector<MergePlanRow> rows = fixture.Rows();

    CheckRow(rows, "/roms/snes/Alpha Quest (Europe).sfc", "add", "content on the official list");
    CheckRow(rows, "/roms/snes/Alpha Quest (USA).sfc", "possible duplicate", "an earlier row");
    CheckRow(rows, "/roms/snes/Beta Racer (USA).zip", "add", "content on the official list");
    CHECK(Row(rows, "/roms/snes/Beta Racer (USA).zip").hash == "md5:" + Md5(BetaInside));
    CHECK(Row(rows, "/roms/snes/Beta Racer (USA).zip").name == "Beta Racer");
    CheckRow(rows, "/roms/snes/Gamma (USA).sfc", "review", "the content is different");
    CheckRow(rows, "/roms/snes/Delta (USA).7z", "add", "name only");
    CheckRow(rows, "/roms/snes/Hack.sfc", "review", "not on the official list");
    CheckRow(rows, "/roms/snes/Have It (Renamed).sfc", "present", "has this content");
    CHECK(Row(rows, "/roms/snes/Have It (Renamed).sfc").matched == "/roms/snes/Have It (USA).sfc");
    CheckRow(rows, "/roms/snes/Known Title (Japan).sfc", "possible duplicate", "a game of this title");
    CheckRow(rows, "/roms/snes/manual.txt", "not a game", "document");
    CheckRow(rows, "/roms/snes/Caf\xC3\xA9, the Game.sfc", "review", "not on the official list");

    CheckRow(rows, "/roms/psx/Disc Game (USA).m3u", "add", "name only");
    CHECK(Row(rows, "/roms/psx/Disc Game (USA).m3u").name == "Disc Game");
    CHECK(Row(rows, "/roms/psx/Disc Game (USA).m3u").size
          == std::to_string(Playlist.size() + Cue1.size() + Cue2.size() + Track1.size() + Track2.size()));
    CheckRow(rows, "/roms/psx/Broken.cue", "review", "missing in the image");

    CheckRow(rows, "/roms/c64/listed.d64", "add", "named by the image's game list");
    CHECK(Row(rows, "/roms/c64/listed.d64").name == "Listed \"Game\"");
    CheckRow(rows, "/roms/c64/unlisted.d64", "review", "not named by");
    CheckRow(rows, "/roms/c64/Side Game (Disk 1).d64", "add", "named by");
    CheckRow(rows, "/roms/c64/Side Game (Disk 2).d64", "add", "named by");
    CheckRow(rows, "/roms/scummvm/Story/story.scummvm", "add", "named by");
    CheckRow(rows, "/roms/scummvm/Lonely.scummvm", "review", "no game folder");

    // snes 10, psx 2, c64 4, scummvm 2: no discs, tracks, media, missing files or left out systems.
    CHECK(rows.size() == 18);
    for (const char* system : {"mame", "daphne", "notasystem", "nes"})
    {
        bool found = false;
        for (const auto& line : result.lines)
            found = found || (line.Find("leftOut") != nullptr && TestToolResult::Text(line, "system") == system);
        INFO(system);
        CHECK(found);
    }
    CHECK(result.SummaryNumber("leftOut") == 4);
    CHECK(result.SummaryNumber("add") == 8);

    // The plan is never written over, and may not lie in the collection's roms.
    const std::string written = ReadText(fixture.plan);
    CHECK(fixture.Plan().code == 2);
    CHECK(ReadText(fixture.plan) == written);
    CHECK(TestToolRun::Run({"merge-plan", Path8(fixture.image.ImagePath()), Path8(fixture.collection), "--out",
                            Path8(fixture.collection / "roms" / "plan.csv")})
              .code
          == 2);
    CHECK(Snapshot(fixture.collection) == before);
}

TEST_CASE("ImageTool merge: without lists, one system, other collection content")
{
    MergeFixture fixture("MergeNoLists");
    // A file of the same name that no list names.
    WriteText(fixture.collection / "roms" / "snes" / "Hack.sfc", "something else");
    const TestToolResult result =
        TestToolRun::Run({"merge-plan", Path8(fixture.image.ImagePath()), Path8(fixture.collection), "--out", Path8(fixture.plan), "--system", "snes"});
    CHECK(result.code == 0);
    const std::vector<MergePlanRow> rows = fixture.Rows();
    CHECK(rows.size() == 10);
    CheckRow(rows, "/roms/snes/Gamma (USA).sfc", "review", "no official list");
    CheckRow(rows, "/roms/snes/Hack.sfc", "possible duplicate", "title");

    CHECK(TestToolRun::Run({"merge-plan", Path8(fixture.image.ImagePath()), Path8(fixture.lists), "--out", Path8(fixture.folder.Path() / "q.csv")}).code == 2);
    CHECK(TestToolRun::Run({"merge-plan", Path8(fixture.image.ImagePath()), Path8(fixture.collection), "--out",
                            Path8(fixture.folder.Path() / "q.csv"), "--system", "nothing"})
              .code
          == 2);
    CHECK(TestToolRun::Run({"merge-apply", Path8(fixture.folder.Path() / "no.csv"), Path8(fixture.image.ImagePath()), Path8(fixture.collection)}).code == 2);
    CHECK_FALSE(fs::exists(fixture.folder.Path() / "q.csv"));
}

TEST_CASE("ImageTool merge: apply copies, lists and can be run again")
{
    MergeFixture fixture("MergeApply");
    REQUIRE(fixture.Plan().code == 0);
    const auto before = Snapshot(fixture.collection);

    const TestToolResult dry = fixture.Apply(fixture.plan, true);
    INFO(dry.out);
    CHECK(dry.code == 0);
    CHECK(Snapshot(fixture.collection) == before);
    CHECK(FilesLike(fixture.folder.Path(), ".applied-").empty());
    CHECK(dry.SummaryNumber("copied") == 13);

    const TestToolResult result = fixture.Apply(fixture.plan);
    INFO(result.out);
    CHECK(result.code == 0);
    CHECK(result.SummaryNumber("copied") == 13);
    const fs::path roms = fixture.collection / "roms";
    CHECK(ReadText(roms / "snes" / "Delta (USA).7z") == TestBytes::ToText(Delta));
    CHECK(ReadText(roms / "psx" / "Disc Game (USA) (Disc 2).bin") == TestBytes::ToText(Track2));
    CHECK(ReadText(roms / "scummvm" / "Story" / "data" / "room.001") == TestBytes::ToText(Story));
    CHECK_FALSE(fs::exists(roms / "snes" / "Hack.sfc"));
    CHECK(FilesLike(roms / "snes", ".part-").empty());

    // The list: the old bytes unchanged, the new entries before the end tag.
    const std::string list = ReadText(roms / "snes" / "gamelist.xml");
    const std::size_t end = CollectionList.find("</gameList>");
    CHECK(list.starts_with(CollectionList.substr(0, end)));
    CHECK(list.ends_with("</gameList>\r\n"));
    const std::string beta = ReadText(roms / "snes" / "Beta Racer (USA).zip");
    CHECK(list.find("\t<game>\r\n\t\t<path>./Beta Racer (USA).zip</path>\r\n\t\t<name>Beta Racer</name>\r\n\t\t<crc32>"
                    + GenericData::StringUtil::ToUpperAscii(Hashes(BetaInside).crc32) + "</crc32>\r\n\t\t<md5>" + Md5(BetaInside)
                    + "</md5>\r\n\t</game>\r\n")
          != std::string::npos);
    const std::vector<fs::path> backups = FilesLike(roms / "snes", ".bak");
    REQUIRE(backups.size() == 1);
    CHECK(ReadText(backups.front()) == CollectionList);
    // A new list; files that only name others get no checksums.
    const std::string psx = ReadText(roms / "psx" / "gamelist.xml");
    CHECK(psx.find("<path>./Disc Game (USA).m3u</path>") != std::string::npos);
    CHECK(psx.find("<md5>") == std::string::npos);
    CHECK(ReadText(roms / "c64" / "gamelist.xml").find("<name>Listed \"Game\"</name>") != std::string::npos);

    const std::vector<fs::path> records = FilesLike(fixture.folder.Path(), ".applied-");
    REQUIRE(records.size() == 1);
    const std::string record = ReadText(records.front());
    CHECK(record.find("\"source\":\"/roms/snes/Delta (USA).7z\"") != std::string::npos);
    CHECK(record.find(Hashes(Delta).sha1) != std::string::npos);
    CHECK(record.find("\"image\":\"Test.img\"") != std::string::npos);

    const auto applied = Snapshot(fixture.collection);
    const TestToolResult again = fixture.Apply(fixture.plan);
    CHECK(again.code == 0);
    CHECK(again.SummaryNumber("copied") == 0);
    CHECK(again.SummaryNumber("present") == 13);
    CHECK(again.SummaryNumber("listEntries") == 0);
    CHECK(Snapshot(fixture.collection) == applied);

    // A new plan finds everything that was added.
    const fs::path second = fixture.folder.Path() / "second.csv";
    REQUIRE(TestToolRun::Run({"merge-plan", Path8(fixture.image.ImagePath()), Path8(fixture.collection), "--out", Path8(second), "--lists",
                              Path8(fixture.lists)})
                .code
            == 0);
    const auto rows = MergePlanFile::Read(second);
    REQUIRE(rows.has_value());
    CHECK(std::ranges::none_of(*rows, [](const MergePlanRow& row) { return row.action == "add"; }));
    CheckRow(*rows, "/roms/psx/Disc Game (USA).m3u", "present", "content");
}

TEST_CASE("ImageTool merge: an edited plan is checked row by row")
{
    MergeFixture fixture("MergeEdited");
    REQUIRE(fixture.Plan().code == 0);
    std::vector<MergePlanRow> rows = fixture.Rows();
    for (MergePlanRow& row : rows)
        row.action = "skip";
    const auto row = [&rows](const std::string& source) -> MergePlanRow& {
        return *std::ranges::find(rows, source, &MergePlanRow::source);
    };
    // Accepted in review.
    row("/roms/snes/Hack.sfc").action = " Add ";
    row("/roms/psx/Broken.cue").action = "add";
    // Unsafe targets.
    row("/roms/snes/Gamma (USA).sfc").action = "add";
    row("/roms/snes/Gamma (USA).sfc").target = "/roms/snes/../../escaped.sfc";
    row("/roms/snes/Delta (USA).7z").action = "add";
    row("/roms/snes/Delta (USA).7z").target = Path8(fixture.folder.Path() / "absolute.7z");
    row("/roms/snes/Alpha Quest (USA).sfc").action = "add";
    row("/roms/snes/Alpha Quest (USA).sfc").target = "/roms/snes/CON.sfc";
    // Changed since the plan.
    row("/roms/snes/Alpha Quest (Europe).sfc").action = "add";
    row("/roms/snes/Alpha Quest (Europe).sfc").size = "12";
    row("/roms/c64/listed.d64").action = "add";
    row("/roms/c64/listed.d64").hash = "md5:" + Md5(Alpha);
    // There already: the same content, and other content.
    row("/roms/snes/Have It (Renamed).sfc").action = "add";
    row("/roms/snes/Have It (Renamed).sfc").target = "/roms/snes/Have It (USA).sfc";
    row("/roms/psx/Disc Game (USA).m3u").action = "add";
    WriteText(fixture.collection / "roms" / "psx" / "Disc Game (USA) (Disc 1).bin", "other");
    const fs::path edited = fixture.folder.Path() / "edited.csv";
    REQUIRE(MergePlanFile::Write(edited, rows).has_value());

    const TestToolResult result = fixture.Apply(edited);
    INFO(result.out);
    CHECK(result.code == 1);
    const fs::path roms = fixture.collection / "roms";
    CHECK(fs::exists(roms / "snes" / "Hack.sfc"));
    CHECK_FALSE(fs::exists(fixture.folder.Path() / "escaped.sfc"));
    CHECK_FALSE(fs::exists(fixture.collection / "escaped.sfc"));
    CHECK_FALSE(fs::exists(fixture.folder.Path() / "absolute.7z"));
    CHECK_FALSE(fs::exists(roms / "snes" / "Alpha Quest (Europe).sfc"));
    CHECK_FALSE(fs::exists(roms / "c64" / "listed.d64"));
    CHECK(ReadText(roms / "psx" / "Disc Game (USA) (Disc 1).bin") == "other");
    // Nothing of a game with a file in the way.
    CHECK_FALSE(fs::exists(roms / "psx" / "Disc Game (USA).m3u"));
    CHECK_FALSE(fs::exists(roms / "psx" / "Disc Game (USA) (Disc 2).bin"));
    // A game with a missing part: what is there, and no entry.
    CHECK(fs::exists(roms / "psx" / "Broken.cue"));
    CHECK_FALSE(fs::exists(roms / "psx" / "gamelist.xml"));
    CHECK(result.out.find("\"not listed\"") != std::string::npos);
    CHECK(result.SummaryNumber("conflicts") == 1);
    CHECK(result.SummaryNumber("failures") == 6);
    CHECK(result.SummaryNumber("present") == 1);
    // The file that was there and had no entry under this name is listed already.
    CHECK(result.SummaryNumber("listEntries") == 1);
}

TEST_CASE("ImageTool merge: a file changed in the image since the plan")
{
    MergeFixture fixture("MergeChanged");
    REQUIRE(fixture.Plan().code == 0);
    TestImageFixture changed("MergeChangedOther", 4096, ImageTree(TestBytes::Pattern(2000, 99)));
    std::vector<MergePlanRow> rows = fixture.Rows();
    for (MergePlanRow& row : rows)
        row.action = row.source == "/roms/snes/Alpha Quest (USA).sfc" ? "add" : "skip";
    const fs::path edited = fixture.folder.Path() / "edited.csv";
    REQUIRE(MergePlanFile::Write(edited, rows).has_value());
    const auto before = Snapshot(fixture.collection);
    const TestToolResult result = fixture.Apply(edited, false, changed.ImagePath());
    CHECK(result.code == 1);
    CHECK(result.out.find("the content changed") != std::string::npos);
    CHECK(Snapshot(fixture.collection) == before);
}

TEST_CASE("ImageTool merge: a list that cannot be read is left alone")
{
    MergeFixture fixture("MergeBadList");
    REQUIRE(fixture.Plan().code == 0);
    // A leftover in the way of replacing the list is found by the dry run too.
    const fs::path leftover = fixture.collection / "roms" / "snes" / "gamelist.xml.tmp";
    WriteText(leftover, "left over");
    const TestToolResult dry = fixture.Apply(fixture.plan, true);
    CHECK(dry.code == 1);
    CHECK(dry.out.find("gamelist.xml.tmp is in the way") != std::string::npos);
    fs::remove(leftover);
    const std::string bad = "<gameList>\xE9</gameList>";
    WriteText(fixture.collection / "roms" / "snes" / "gamelist.xml", bad);
    const TestToolResult result = fixture.Apply(fixture.plan);
    CHECK(result.code == 1);
    CHECK(ReadText(fixture.collection / "roms" / "snes" / "gamelist.xml") == bad);
    CHECK(result.out.find("is left alone") != std::string::npos);
    CHECK(fs::exists(fixture.collection / "roms" / "snes" / "Delta (USA).7z"));
}

TEST_CASE("ImageTool merge: cancelled and run again")
{
    MergeFixture fixture("MergeCancel");
    const auto empty = Snapshot(fixture.collection);
    std::atomic<bool> cancel{true};
    const TestToolResult planned = TestToolRun::Run(
        {"merge-plan", Path8(fixture.image.ImagePath()), Path8(fixture.collection), "--out", Path8(fixture.plan)}, {}, &cancel);
    CHECK(planned.code == 1);
    CHECK_FALSE(fs::exists(fixture.plan));

    REQUIRE(fixture.Plan().code == 0);
    cancel = false;
    CancelAfterCopy buffer(cancel);
    std::ostream out(&buffer);
    std::ostringstream err;
    std::istringstream in;
    ImageToolContext context(out, err, in, &cancel);
    const std::vector<std::string> arguments = {"merge-apply", Path8(fixture.plan), Path8(fixture.image.ImagePath()), Path8(fixture.collection), "--quiet"};
    CHECK(ImageToolRunner::Run(arguments, context) == 1);
    CHECK(buffer.str().find("\"cancelled\":true") != std::string::npos);
    CHECK(Snapshot(fixture.collection) != empty);
    // Stopped after the first file: the last system was not reached.
    CHECK_FALSE(fs::exists(fixture.collection / "roms" / "snes" / "Delta (USA).7z"));

    const TestToolResult again = fixture.Apply(fixture.plan);
    CHECK(again.code == 0);
    CHECK(again.SummaryNumber("present") >= 1);
    CHECK(again.SummaryNumber("copied") + again.SummaryNumber("present") == 13);
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(fixture.collection))
        CHECK(GenericData::Path::ToUtf8(entry.path()).find(".part-") == std::string::npos);
}

TEST_CASE("ImageTool merge: a large file whose title is there is not hashed")
{
    TestShareTree tree;
    tree.AddFile("/roms/psx/Big Game (Japan).chd", TestBytes::Pattern(65ull * 1024 * 1024, 7));
    TestImageFixture image("MergeLargeImage", 4096, tree, false, 80ull * 1024 * 1024);
    TestFolder folder("MergeLarge");
    WriteText(folder.Path() / "Collection" / "roms" / "psx" / "Big Game (USA).chd", "small");
    const TestToolResult result = TestToolRun::Run(
        {"merge-plan", Path8(image.ImagePath()), Path8(folder.Path() / "Collection"), "--out", Path8(folder.Path() / "plan.csv")});
    CHECK(result.code == 0);
    const auto rows = MergePlanFile::Read(folder.Path() / "plan.csv");
    REQUIRE(rows.has_value());
    REQUIRE(rows->size() == 1);
    CHECK(rows->front().action == "possible duplicate");
    CHECK(rows->front().reason.find("over 64 MB") != std::string::npos);
    CHECK(rows->front().hash.empty());
}

TEST_CASE("ImageTool merge: translation tags")
{
    CHECK(MergeOfficialList::WithoutTranslationTags("Game (Japan) (Translated En)") == "Game (Japan)");
    CHECK(MergeOfficialList::WithoutTranslationTags("Game (Japan) [T-En by Someone v1.0]") == "Game (Japan)");
    CHECK(MergeOfficialList::WithoutTranslationTags("Game [T+Eng] (Japan)") == "Game (Japan)");
    CHECK(MergeOfficialList::WithoutTranslationTags("Game (Japan) (Rev 1) [!]") == "Game (Japan) (Rev 1) [!]");
}

TEST_CASE("ImageTool merge: versions of the same game")
{
    const Bytes parentFile = TestBytes::Pattern(800, 101);
    const Bytes cloneFile = TestBytes::Pattern(810, 102);
    TestShareTree tree;
    // In the collection under another official title: found by its content, and by its name.
    tree.AddFile("/roms/snes/Hoshi no Bouken (Japan).sfc", TestBytes::Pattern(820, 103));
    tree.AddFile("/roms/snes/Long Name of the Quest (USA).sfc", TestBytes::Pattern(830, 104));
    // The original of a translated copy that the collection has.
    tree.AddFile("/roms/snes/Madou Monogatari (Japan).sfc", TestBytes::Pattern(840, 105));
    // A clone without its parent.
    tree.AddFile("/roms/snes/Orphan (Japan).sfc", TestBytes::Pattern(850, 106));
    // Parent and clone, the parent first by name and last by name.
    tree.AddFile("/roms/snes/Aaa First (USA).sfc", parentFile);
    tree.AddFile("/roms/snes/Zzz Clone of First (Japan).sfc", cloneFile);
    tree.AddFile("/roms/snes/Bbb Clone of Last (Japan).sfc", TestBytes::Pattern(860, 107));
    tree.AddFile("/roms/snes/Yyy Last (USA).sfc", TestBytes::Pattern(870, 108));
    // Discs are titles of their own.
    tree.AddFile("/roms/psx/Saga (USA) (Disc 1).chd", TestBytes::Pattern(880, 109));
    tree.AddFile("/roms/psx/Saga (USA) (Disc 2).chd", TestBytes::Pattern(890, 110));
    TestImageFixture image("MergeVersionsImage", 4096, tree);

    TestFolder folder("MergeVersions");
    const fs::path collection = folder.Path() / "Collection";
    const Bytes european = TestBytes::Pattern(900, 111);
    // Listed with its checksum under a file name that no list knows.
    WriteBytes(collection / "roms" / "snes" / "star.sfc", european);
    WriteText(collection / "roms" / "snes" / "gamelist.xml",
              "<gameList><game><path>./star.sfc</path><md5>" + Md5(european) + "</md5></game></gameList>");
    WriteText(collection / "roms" / "snes" / "Quest (Europe).sfc", "quest");
    WriteText(collection / "roms" / "snes" / "Sorcery Tale (Japan) [T-En by Someone].sfc", "translated");
    WriteText(collection / "roms" / "psx" / "Saga (Europe) (Disc 1).chd", "disc one");

    const auto snes = [&](bool clones) {
        const auto entry = [clones](const std::string& name, const std::string& parent, const Bytes& file) {
            return clones && !parent.empty() ? CloneText(name, parent, file) : DatEntryText(name, {file});
        };
        return Dat(entry("Star Voyage (Europe)", "", european)
                   + entry("Hoshi no Bouken (Japan)", "Star Voyage (Europe)", TestBytes::Pattern(820, 103))
                   + entry("Quest (Europe)", "", TestBytes::Pattern(10, 1))
                   + entry("Long Name of the Quest (USA)", "Quest (Europe)", TestBytes::Pattern(830, 104))
                   + entry("Sorcery Tale (Japan)", "", TestBytes::Pattern(11, 1))
                   + entry("Madou Monogatari (Japan)", "Sorcery Tale (Japan)", TestBytes::Pattern(840, 105))
                   + entry("Parent Elsewhere (USA)", "", TestBytes::Pattern(12, 1))
                   + entry("Orphan (Japan)", "Parent Elsewhere (USA)", TestBytes::Pattern(850, 106))
                   + entry("Aaa First (USA)", "", parentFile) + entry("Zzz Clone of First (Japan)", "Aaa First (USA)", cloneFile)
                   + entry("Bbb Clone of Last (Japan)", "Yyy Last (USA)", TestBytes::Pattern(860, 107))
                   + entry("Yyy Last (USA)", "", TestBytes::Pattern(870, 108)));
    };
    const fs::path lists = folder.Path() / "Lists";
    WriteText(lists / "snes" / "made-up.dat", snes(true));
    WriteText(lists / "psx" / "made-up.dat",
              Dat(DatEntryText("Saga (Europe) (Disc 1)", {TestBytes::Pattern(13, 1)}) + DatEntryText("Saga (Europe) (Disc 2)", {TestBytes::Pattern(14, 1)})
                  + CloneText("Saga (USA) (Disc 1)", "Saga (Europe) (Disc 1)", TestBytes::Pattern(880, 109))
                  + CloneText("Saga (USA) (Disc 2)", "Saga (Europe) (Disc 2)", TestBytes::Pattern(890, 110))));

    const auto plan = [&](const std::string& file) {
        const TestToolResult result = TestToolRun::Run(
            {"merge-plan", Path8(image.ImagePath()), Path8(collection), "--out", Path8(folder.Path() / file), "--lists", Path8(lists)});
        INFO(result.out);
        REQUIRE(result.code == 0);
        const auto rows = MergePlanFile::Read(folder.Path() / file);
        REQUIRE(rows.has_value());
        return *rows;
    };

    const std::vector<MergePlanRow> rows = plan("clones.csv");
    CheckRow(rows, "/roms/snes/Hoshi no Bouken (Japan).sfc", "possible duplicate", "another version of this game");
    CHECK(Row(rows, "/roms/snes/Hoshi no Bouken (Japan).sfc").matched == "/roms/snes/star.sfc");
    CheckRow(rows, "/roms/snes/Long Name of the Quest (USA).sfc", "possible duplicate", "another version of this game");
    CHECK(Row(rows, "/roms/snes/Long Name of the Quest (USA).sfc").matched == "/roms/snes/Quest (Europe).sfc");
    CheckRow(rows, "/roms/snes/Madou Monogatari (Japan).sfc", "possible duplicate", "another version of this game");
    CheckRow(rows, "/roms/snes/Orphan (Japan).sfc", "review", "another version is preferred");
    CHECK(Row(rows, "/roms/snes/Orphan (Japan).sfc").matched == "Parent Elsewhere (USA)");
    CheckRow(rows, "/roms/snes/Aaa First (USA).sfc", "add", "content on the official list");
    CheckRow(rows, "/roms/snes/Zzz Clone of First (Japan).sfc", "review", "another version is preferred");
    CheckRow(rows, "/roms/snes/Bbb Clone of Last (Japan).sfc", "review", "another version is preferred");
    CheckRow(rows, "/roms/snes/Yyy Last (USA).sfc", "add", "content on the official list");
    CheckRow(rows, "/roms/psx/Saga (USA) (Disc 1).chd", "possible duplicate", "another version of this game");
    CheckRow(rows, "/roms/psx/Saga (USA) (Disc 2).chd", "review", "another version is preferred");

    // Without "cloneof" every title is a game of its own.
    WriteText(lists / "snes" / "made-up.dat", snes(false));
    const std::vector<MergePlanRow> plain = plan("plain.csv");
    for (const char* source : {"Hoshi no Bouken (Japan)", "Long Name of the Quest (USA)", "Madou Monogatari (Japan)", "Orphan (Japan)",
                               "Aaa First (USA)", "Zzz Clone of First (Japan)", "Bbb Clone of Last (Japan)", "Yyy Last (USA)"})
        CheckRow(plain, "/roms/snes/" + std::string(source) + ".sfc", "add", "content on the official list");

    // The clrmamepro form.
    const auto game = [](const std::string& name, const std::string& parent, const Bytes& file) {
        const GenericData::HashResult hashes = Hashes(file);
        return "game (\n\tname \"" + name + "\"\n" + (parent.empty() ? "" : "\tcloneof \"" + parent + "\"\n") + "\trom ( name \"x\" size "
               + std::to_string(hashes.size) + " crc " + hashes.crc32 + " md5 " + hashes.md5 + " )\n)\n";
    };
    WriteText(lists / "snes" / "made-up.dat", "clrmamepro (\n\tname \"Made up\"\n)\n" + game("Aaa First (USA)", "", parentFile)
                                                  + game("Zzz Clone of First (Japan)", "Aaa First (USA)", cloneFile));
    const std::vector<MergePlanRow> text = plan("text.csv");
    CheckRow(text, "/roms/snes/Aaa First (USA).sfc", "add", "content on the official list");
    CheckRow(text, "/roms/snes/Zzz Clone of First (Japan).sfc", "review", "another version is preferred");
}

TEST_CASE("ImageTool merge: two files of one game, only one is added")
{
    TestShareTree tree;
    tree.AddFile("/roms/snes/Solo (USA).sfc", TestBytes::Pattern(500, 120));
    tree.AddFile("/roms/snes/other/Different Words (USA).sfc", TestBytes::Pattern(510, 121));
    TestImageFixture image("MergeOneGameImage", 4096, tree);
    TestFolder folder("MergeOneGame");
    fs::create_directories(folder.Path() / "Collection" / "roms" / "snes");
    // One title with two dumps.
    WriteText(folder.Path() / "Lists" / "snes" / "a.dat", Dat(DatEntryText("Solo (USA)", {TestBytes::Pattern(500, 120)})));
    WriteText(folder.Path() / "Lists" / "snes" / "b.dat", Dat(DatEntryText("Solo (USA)", {TestBytes::Pattern(510, 121)})));
    REQUIRE(TestToolRun::Run({"merge-plan", Path8(image.ImagePath()), Path8(folder.Path() / "Collection"), "--out",
                              Path8(folder.Path() / "plan.csv"), "--lists", Path8(folder.Path() / "Lists")})
                .code
            == 0);
    const auto rows = MergePlanFile::Read(folder.Path() / "plan.csv");
    REQUIRE(rows.has_value());
    CheckRow(*rows, "/roms/snes/other/Different Words (USA).sfc", "add", "content on the official list");
    CheckRow(*rows, "/roms/snes/Solo (USA).sfc", "possible duplicate", "another version of this game");
}

TEST_CASE("ImageTool merge: empty files and playlists do not say which game it is")
{
    TestShareTree tree;
    const auto text = [&tree](const std::string& path, const std::string& content) { tree.AddFile(path, TestBytes::FromText(content)); };
    text("/roms/scummvm/gamelist.xml",
         "<gameList>" + Game("./One Folder/first.scummvm", "First") + Game("./Two Folder/second.scummvm", "Second") + "</gameList>");
    text("/roms/scummvm/One Folder/first.scummvm", "");
    text("/roms/scummvm/One Folder/data.000", "one");
    text("/roms/scummvm/Two Folder/second.scummvm", "");
    text("/roms/scummvm/Two Folder/data.000", "two");
    text("/roms/c64/gamelist.xml", "<gameList>" + Game("./north/Northern.m3u", "Northern") + Game("./south/Southern.m3u", "Southern")
                                       + Game("./Nothing Here.prg", "Nothing Here") + "</gameList>");
    text("/roms/c64/north/Northern.m3u", "disk.d64\n");
    text("/roms/c64/north/disk.d64", "north disk");
    text("/roms/c64/south/Southern.m3u", "disk.d64\n");
    text("/roms/c64/south/disk.d64", "south disk");
    text("/roms/c64/Nothing Here.prg", "");
    TestImageFixture image("MergeEmptyImage", 4096, tree);

    TestFolder folder("MergeEmpty");
    const fs::path collection = folder.Path() / "Collection";
    const Bytes none;
    // An empty file and a playlist like those of the image, listed with their checksums.
    WriteText(collection / "roms" / "c64" / "Void.prg", "");
    WriteText(collection / "roms" / "c64" / "Western.m3u", "disk.d64\n");
    WriteText(collection / "roms" / "c64" / "gamelist.xml",
              "<gameList><game><path>./Void.prg</path><md5>" + Md5(none) + "</md5></game><game><path>./Western.m3u</path><md5>"
                  + Md5(TestBytes::FromText("disk.d64\n")) + "</md5></game></gameList>");
    fs::create_directories(collection / "roms" / "scummvm");

    REQUIRE(TestToolRun::Run({"merge-plan", Path8(image.ImagePath()), Path8(collection), "--out", Path8(folder.Path() / "plan.csv")}).code == 0);
    const auto rows = MergePlanFile::Read(folder.Path() / "plan.csv");
    REQUIRE(rows.has_value());
    for (const char* source : {"/roms/scummvm/One Folder/first.scummvm", "/roms/scummvm/Two Folder/second.scummvm",
                               "/roms/c64/north/Northern.m3u", "/roms/c64/south/Southern.m3u", "/roms/c64/Nothing Here.prg"})
        CheckRow(*rows, source, "add", "named by the image's game list");
}

TEST_CASE("ImageTool merge: ScummVM games by their id")
{
    TestShareTree tree;
    std::string list = "<gameList>";
    const auto game = [&tree, &list](const std::string& path, const std::string& content) {
        list += Game("./" + path, path.substr(path.find('/') + 1));
        tree.AddFile("/roms/scummvm/" + path, TestBytes::FromText(content));
        tree.AddFile("/roms/scummvm/" + path.substr(0, path.find('/')) + "/data.000", TestBytes::FromText(path));
    };
    game("Discworld 1/dw.scummvm", "");
    game("Mistress/start.scummvm", "agos:Elvira1\r\n");
    game("Made Sky/queen.scummvm", "made:queen");
    game("Prince/gob2.scummvm", "A Made Up Title 2");
    game("Colon/gob3.scummvm", "Made Up: The Title");
    game("Alpha/My Game (CD).scummvm", "");
    game("Beta/Their Game (CD).scummvm", "");
    game("Monkey EN/mi-en.scummvm", "scumm:monkey");
    game("Monkey FR/mi-fr.scummvm", "monkey");
    game("Broken Sword/bs.scummvm", "sword:swordx");
    tree.AddFile("/roms/scummvm/gamelist.xml", TestBytes::FromText(list + "</gameList>"));
    TestImageFixture image("MergeScummImage", 4096, tree);

    TestFolder folder("MergeScumm");
    const fs::path scummvm = folder.Path() / "Collection" / "roms" / "scummvm";
    WriteText(scummvm / "Discworld 1 (CD DOS v2)" / "tw.scummvm", "tinsel:dw\n");
    WriteText(scummvm / "Horror" / "elvira1.scummvm", "");
    WriteText(scummvm / "Buffoon" / "two.scummvm", "gob:gob2");
    WriteText(scummvm / "Quest" / "three.scummvm", "gob:gob3");
    WriteText(scummvm / "Other Sky" / "sky.scummvm", "sky:queen");
    WriteText(scummvm / "Broken Sword" / "sword1.scummvm", "sword:sword1");

    REQUIRE(TestToolRun::Run({"merge-plan", Path8(image.ImagePath()), Path8(folder.Path() / "Collection"), "--out", Path8(folder.Path() / "plan.csv")})
                .code
            == 0);
    const auto rows = MergePlanFile::Read(folder.Path() / "plan.csv");
    REQUIRE(rows.has_value());
    CheckRow(*rows, "/roms/scummvm/Discworld 1/dw.scummvm", "possible duplicate", "the collection has this ScummVM game");
    CHECK(Row(*rows, "/roms/scummvm/Discworld 1/dw.scummvm").matched == "/roms/scummvm/Discworld 1 (CD DOS v2)/tw.scummvm");
    CheckRow(*rows, "/roms/scummvm/Mistress/start.scummvm", "possible duplicate", "the collection has this ScummVM game");
    CheckRow(*rows, "/roms/scummvm/Prince/gob2.scummvm", "possible duplicate", "the collection has this ScummVM game");
    CheckRow(*rows, "/roms/scummvm/Colon/gob3.scummvm", "possible duplicate", "the collection has this ScummVM game");
    CheckRow(*rows, "/roms/scummvm/Made Sky/queen.scummvm", "add", "named by the image's game list");
    CheckRow(*rows, "/roms/scummvm/Alpha/My Game (CD).scummvm", "add", "named by the image's game list");
    CheckRow(*rows, "/roms/scummvm/Beta/Their Game (CD).scummvm", "add", "named by the image's game list");
    CheckRow(*rows, "/roms/scummvm/Monkey EN/mi-en.scummvm", "add", "named by the image's game list");
    CheckRow(*rows, "/roms/scummvm/Monkey FR/mi-fr.scummvm", "possible duplicate", "an earlier row has this ScummVM game");
    CheckRow(*rows, "/roms/scummvm/Broken Sword/bs.scummvm", "possible duplicate", "a game of this title");
}
