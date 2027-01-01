// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "BlockHasher.h"
#include "ImageTool/ExtractDestination.h"
#include "ImageTool/ExtractNames.h"
#include "ImageTool/FileExtractor.h"
#include "ImageTool/GlobPattern.h"
#include "ImageTool/ImageToolArguments.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/JsonLine.h"
#include "ImageTool/PathFilter.h"
#include "ImageTool/PathListReader.h"
#include "ImageTool/ShareArgument.h"
#include "Sources/FileSource.h"
#include "MemoryReadSource.h"
#include "Path.h"
#include "Sources/DiskImage.h"
#include "Sources/SharePath.h"
#include "Support/TestBytes.h"
#include "Support/TestDiskImage.h"
#include "Support/TestFolder.h"
#include "Support/TestImageFixture.h"
#include "Support/TestShareTree.h"
#include "Support/TestToolRun.h"
#include "Support/TestZipWriter.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::JsonValue;
namespace fs = std::filesystem;

namespace
{

std::vector<std::byte> ReadAll(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i)
        bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

GenericData::HashResult Reference(const std::vector<std::byte>& bytes)
{
    GenericData::BlockHasher hasher;
    hasher.Update(bytes);
    return hasher.Result();
}

std::string Path8(const fs::path& path)
{
    return GenericData::Path::ToNativeUtf8(path);
}

// The test tree: the usual one (games, stress files, links) plus a sparse file, zips and names that need care.
TestShareTree MakeTree(std::uint32_t blockSize)
{
    TestShareTree tree = TestShareTree::Everything(blockSize);

    // Ten blocks: data, hole, data, hole, data (two blocks each); the bytes of the holes are zero.
    std::vector<std::byte> sparse = TestBytes::Pattern(10ull * blockSize, 21);
    for (const std::size_t block : {2u, 3u, 6u, 7u})
        std::fill_n(sparse.begin() + static_cast<std::ptrdiff_t>(block * blockSize), blockSize, std::byte{0});
    TestExt4FileLayout sparseLayout;
    sparseLayout.maxBlocksPerExtent = 2;
    sparseLayout.holeBetweenExtents = true;
    tree.AddFile("/roms/sparse/Sparse.bin", sparse, sparseLayout);

    tree.AddFile("/roms/zips/One.zip", TestZipWriter::SingleEntry("One Inside.sfc", TestBytes::Pattern(3000, 31), true));
    tree.AddFile("/roms/zips/Two.zip", TestZipWriter::Build({{"a.bin", TestBytes::Pattern(100, 32), false, false}, {"b.bin", TestBytes::Pattern(100, 33), false, false}}));
    tree.AddFile("/roms/zips/WithFolder.zip",
                 TestZipWriter::Build({{"inside/", {}, true, false}, {"inside/Only.nes", TestBytes::Pattern(500, 34), false, false}}));
    tree.AddFile("/roms/zips/Broken.zip", TestBytes::Pattern(400, 35));

    tree.AddFile("/roms/a/Same.bin", TestBytes::Pattern(64, 47));
    tree.AddFile("/roms/b/Same.bin", TestBytes::Pattern(64, 48));

    tree.AddFile("/odd/say \"hi\" \xC3\xA9.txt", TestBytes::Pattern(50, 41));
    tree.AddFile("/odd/tab\there.txt", TestBytes::Pattern(51, 42));
    tree.AddFile("/odd/colon: star*.txt", TestBytes::Pattern(52, 43));
    tree.AddFile("/odd/CON.txt", TestBytes::Pattern(53, 44));
    tree.AddFile("/odd/dots..", TestBytes::Pattern(54, 45));
    tree.AddFile("/odd/bad\xFF.bin", TestBytes::Pattern(55, 46));
    return tree;
}

std::vector<std::string> FilePaths(const TestShareTree& tree)
{
    std::vector<std::string> paths;
    for (const TestShareEntry& entry : tree.Entries())
    {
        if (!entry.isDirectory && !entry.isSymlink)
            paths.push_back(entry.path);
    }
    return paths;
}

// Directories and links by count.
std::set<std::string> DirectoryPaths(const TestShareTree& tree)
{
    std::set<std::string> dirs;
    for (const TestShareEntry& entry : tree.Entries())
    {
        std::string path = entry.isDirectory ? entry.path : entry.path.substr(0, entry.path.rfind('/'));
        while (path.size() > 1)
        {
            dirs.insert(path);
            path = path.substr(0, path.rfind('/'));
        }
    }
    return dirs;
}

std::vector<std::string> Words(std::initializer_list<const char*> words)
{
    return std::vector<std::string>(words.begin(), words.end());
}

std::vector<std::string> Join(std::vector<std::string> first, const std::vector<std::string>& second)
{
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

} // namespace

TEST_CASE("ImageTool: arguments")
{
    const auto parse = [](std::vector<std::string> arguments) { return ImageToolArguments::Parse(arguments); };

    SUBCASE("every command with its options")
    {
        auto list = parse(Words({"list", "D:\\Example\\a.img", "/roms", "-r", "--include", "**/*.zip", "--exclude=**/media", "--include", "*.nes", "--quiet"}));
        REQUIRE(list.has_value());
        CHECK(list->command == ImageToolCommand::List);
        CHECK(list->image == "D:\\Example\\a.img");
        CHECK(list->paths == Words({"/roms"}));
        CHECK(list->recursive);
        CHECK(list->quiet);
        CHECK(list->include == Words({"**/*.zip", "*.nes"}));
        CHECK(list->exclude == Words({"**/media"}));

        auto extract = parse(Words({"extract", "a.img", "--to", "out", "--strip", "1", "/roms/a.sfc", "-"}));
        REQUIRE(extract.has_value());
        CHECK(extract->to == "out");
        CHECK(extract->strip == 1);
        CHECK(extract->fromStdin);
        auto listed = parse(Words({"extract", "a.img", "--to", "out", "--from-list", "wanted.txt"}));
        REQUIRE(listed.has_value());
        CHECK(listed->fromListFile == "wanted.txt");
        CHECK(parse(Words({"hash", "a.img", "--from-list", "-"}))->fromStdin);
        CHECK(extract->paths == Words({"/roms/a.sfc"}));

        auto tree = parse(Words({"extract-tree", "a.img", "/roms/daphne/game.daphne", "--to", "out"}));
        REQUIRE(tree.has_value());
        CHECK(tree->command == ImageToolCommand::ExtractTree);

        CHECK(parse(Words({"list", "a.img"}))->paths == Words({"/"}));
        CHECK(parse(Words({"hash", "a.img", "--raw", "-"}))->raw);
        CHECK(parse(Words({"cat", "a.img", "/x"}))->command == ImageToolCommand::Cat);
        CHECK(parse(Words({"partitions", "a.img"}))->command == ImageToolCommand::Partitions);
        CHECK(parse(Words({"help"}))->command == ImageToolCommand::Help);
        CHECK(parse(Words({"--version"}))->command == ImageToolCommand::Version);
        // After "--" a path may start with a dash.
        CHECK(parse(Words({"hash", "a.img", "--", "-odd"}))->paths == Words({"-odd"}));
    }

    SUBCASE("usage errors")
    {
        CHECK_FALSE(parse({}).has_value());
        CHECK_FALSE(parse(Words({"frobnicate"})).has_value());
        CHECK_FALSE(parse(Words({"list"})).has_value());
        CHECK_FALSE(parse(Words({"list", "a.img", "/a", "/b"})).has_value());
        CHECK_FALSE(parse(Words({"list", "a.img", "--bogus"})).has_value());
        CHECK_FALSE(parse(Words({"list", "a.img", "--include"})).has_value());
        CHECK_FALSE(parse(Words({"hash", "a.img"})).has_value());
        CHECK_FALSE(parse(Words({"cat", "a.img"})).has_value());
        CHECK_FALSE(parse(Words({"cat", "a.img", "/a", "/b"})).has_value());
        CHECK_FALSE(parse(Words({"extract", "a.img", "/a"})).has_value());
        CHECK_FALSE(parse(Words({"extract", "a.img", "--to", "x", "--flat", "--strip", "1", "/a"})).has_value());
        CHECK_FALSE(parse(Words({"extract", "a.img", "--to", "x", "--strip", "-1", "/a"})).has_value());
        CHECK_FALSE(parse(Words({"extract-tree", "a.img", "/a", "--to", "x", "--flat"})).has_value());
        CHECK_FALSE(parse(Words({"hash", "a.img", "/a", "--to", "x"})).has_value());
        CHECK_FALSE(parse(Words({"partitions", "a.img", "/a"})).has_value());
        CHECK_FALSE(parse(Words({"cat", "a.img", "/a", "-"})).has_value());
        CHECK_FALSE(parse(Words({"hash", "a.img", "-", "--from-list", "x.txt"})).has_value());
    }
}

TEST_CASE("ImageTool: glob patterns")
{
    CHECK(GlobPattern::Matches("*.zip", "Game.zip"));
    CHECK(GlobPattern::Matches("*.ZIP", "game.Zip"));
    CHECK_FALSE(GlobPattern::Matches("*.zip", "sub/Game.zip"));
    CHECK(GlobPattern::Matches("**/*.zip", "Game.zip"));
    CHECK(GlobPattern::Matches("**/*.zip", "a/b/c/Game.zip"));
    CHECK_FALSE(GlobPattern::Matches("**/*.zip", "a/b/c/Game.7z"));
    CHECK(GlobPattern::Matches("snes/**", "snes"));
    CHECK(GlobPattern::Matches("snes/**", "snes/a/b.sfc"));
    CHECK_FALSE(GlobPattern::Matches("snes/**", "snes2/a"));
    CHECK(GlobPattern::Matches("**/media", "snes/media"));
    CHECK(GlobPattern::Matches("**/media", "media"));
    CHECK(GlobPattern::Matches("**", "anything/at/all"));
    CHECK(GlobPattern::Matches("Game ?.sfc", "game 1.sfc"));
    CHECK_FALSE(GlobPattern::Matches("Game ?.sfc", "game 12.sfc"));
    CHECK_FALSE(GlobPattern::Matches("?", "a/b"));
    CHECK(GlobPattern::Matches("a*b*c", "aXXbYYc"));
    CHECK_FALSE(GlobPattern::Matches("a*b*c", "aXXbYY"));
    CHECK(GlobPattern::Matches("snes\\*.sfc", "snes/a.sfc"));
    CHECK(GlobPattern::Matches("/snes/*", "snes/a.sfc"));
    CHECK(GlobPattern::Matches("*caf\xC3\xA9*", "My caf\xC3\xA9 game"));

    const PathFilter filter({"**/*.zip", "**/*.nes"}, {"**/media", "**/skip*"});
    CHECK(filter.IsWanted("a/b.zip"));
    CHECK(filter.IsWanted("b.nes"));
    CHECK_FALSE(filter.IsWanted("b.sfc"));
    CHECK_FALSE(filter.IsWanted("skipped.zip"));
    CHECK(filter.IsExcluded("x/media"));
    CHECK_FALSE(filter.IsExcluded("x/medias"));
    CHECK(PathFilter().IsWanted("anything"));
}

TEST_CASE("ImageTool: list files, names, share arguments")
{
    SUBCASE("a list file")
    {
        std::istringstream in("\xEF\xBB\xBF# a comment\r\n\r\n/roms/snes/A.sfc\r\n   roms\\nes\\B.nes  \n#/roms/no.sfc\n\n/roms/caf\xC3\xA9.bin");
        const std::vector<std::string> paths = PathListReader::ReadStream(in);
        REQUIRE(paths.size() == 3);
        CHECK(paths[0] == "/roms/snes/A.sfc");
        CHECK(paths[1] == "roms\\nes\\B.nes");
        CHECK(paths[2] == "/roms/caf\xC3\xA9.bin");
        CHECK(ShareArgument::Normalize(paths[1]) == "/roms/nes/B.nes");
        CHECK(ShareArgument::Normalize("roms//snes/./x/../A.sfc") == "/roms/snes/A.sfc");
        CHECK_FALSE(PathListReader::ReadFile("Z:/Example/does-not-exist.txt").has_value());
    }

    SUBCASE("names on this computer")
    {
        CHECK(ExtractNames::IsPlain("Game (USA).sfc"));
        CHECK(ExtractNames::Safe("Game (USA).sfc") == "Game (USA).sfc");
        CHECK(ExtractNames::Safe("a:b*c?d\"e<f>g|h") == "a_b_c_d_e_f_g_h");
        CHECK(ExtractNames::Safe("dots..") == "dots._");
        CHECK(ExtractNames::Safe("trailing ") == "trailing_");
        CHECK(ExtractNames::Safe("CON") == "_CON");
        CHECK(ExtractNames::Safe("con.txt") == "_con.txt");
        CHECK(ExtractNames::Safe("COM3.rom") == "_COM3.rom");
        CHECK(ExtractNames::Safe("COM10.rom") == "COM10.rom");
        CHECK(ExtractNames::Safe("CONSOLE.rom") == "CONSOLE.rom");
        CHECK(ExtractNames::Safe("a\x01" "b") == "a_b");
        CHECK(ExtractNames::Safe("..") == "_");
    }

    SUBCASE("destinations")
    {
        const auto keep = ExtractDestination::Parts("/roms/snes/Game.sfc", false, 0);
        REQUIRE(keep.has_value());
        CHECK(*keep == Words({"roms", "snes", "Game.sfc"}));
        CHECK(*ExtractDestination::Parts("/roms/snes/Game.sfc", true, 0) == Words({"Game.sfc"}));
        CHECK(*ExtractDestination::Parts("/roms/snes/Game.sfc", false, 1) == Words({"snes", "Game.sfc"}));
        CHECK(*ExtractDestination::Parts("/roms/snes/Game.sfc", false, 2) == Words({"Game.sfc"}));
        CHECK_FALSE(ExtractDestination::Parts("/roms/snes/Game.sfc", false, 3).has_value());
        CHECK_FALSE(ExtractDestination::Parts("/", false, 0).has_value());

        bool renamed = false;
        const fs::path plain = ExtractDestination::Join("X:/Example", Words({"roms", "Game.sfc"}), renamed);
        CHECK_FALSE(renamed);
        CHECK(plain == fs::path("X:/Example") / "roms" / "Game.sfc");
        const fs::path odd = ExtractDestination::Join("X:/Example", Words({"roms", "a:b.sfc"}), renamed);
        CHECK(renamed);
        CHECK(odd.filename() == fs::path("a_b.sfc"));
    }
}

TEST_CASE("ImageTool: JSON lines")
{
    JsonLine line;
    line.Add("path", "/odd/say \"hi\"\\\t\x01 caf\xC3\xA9.txt").Add("size", std::uint64_t{12345678901ull}).AddBool("ok", true).AddSeconds("seconds", 1.23456);
    CHECK(line.ToText() == R"({"path":"/odd/say \"hi\"\\\t\u0001 caf)" "\xC3\xA9" R"(.txt","size":12345678901,"ok":true,"seconds":1.235})");

    // Bytes that are not UTF-8 become U+FFFD, so that a line is always valid JSON.
    CHECK(JsonLine::CleanUtf8("a\xFF" "b") == "a\xEF\xBF\xBD" "b");
    CHECK(JsonLine::CleanUtf8("caf\xC3\xA9") == "caf\xC3\xA9");
    CHECK(JsonLine::CleanUtf8("x\xC3") == "x\xEF\xBF\xBD");
    JsonLine bad;
    bad.Add("path", "bad\xFF.bin");
    TestToolResult parsed;
    parsed.out = bad.ToText() + "\n";
    TestToolRun::ParseLines(parsed);
    CHECK(parsed.allJson);

    CHECK(ImageToolProgress::FormatLine(3, 10, 5 * 1024 * 1024, 50 * 1024 * 1024, 12.5) == "progress: 3/10 files, 5.0 MB of 50.0 MB, 12.5 MB/s");
    CHECK(ImageToolProgress::FormatLine(3, 0, 5ull * 1024 * 1024 * 1024, 0, 1.0) == "progress: 3 files, 5.00 GB, 1.0 MB/s");
}

namespace
{

// One image for the tests that only read it.
struct ToolFixture
{
    explicit ToolFixture(const std::string& name, std::uint32_t blockSize = 4096, bool is64Bit = false)
        : image(name, blockSize, MakeTree(blockSize), is64Bit), imagePath(Path8(image.ImagePath()))
    {
    }

    const std::vector<std::byte>& BytesOf(const std::string& path) const
    {
        const TestShareEntry* entry = image.Tree().Find(path);
        REQUIRE(entry != nullptr);
        return entry->bytes;
    }

    TestImageFixture image;
    std::string imagePath;
};

std::string DestinationOf(const TestToolResult& result, const std::string& sharePath)
{
    const GenericData::JsonValue* line = result.ForPath(sharePath);
    REQUIRE(line != nullptr);
    return TestToolResult::Text(*line, "destination");
}

// Every file of the tree under `target` is as in the tree (the path below `root` is kept).
void CheckExtracted(const ToolFixture& fixture, const fs::path& target, const std::string& prefix, const std::vector<std::string>& expectedFiles)
{
    for (const std::string& path : expectedFiles)
    {
        const std::string relative = path.substr(prefix.size());
        std::vector<std::string> parts;
        for (const std::string& part : SharePath::Split(relative))
            parts.push_back(ExtractNames::Safe(part));
        fs::path local = target;
        for (const std::string& part : parts)
            local /= GenericData::Path::FromUtf8(part);
        INFO(path);
        REQUIRE(fs::exists(local));
        CHECK(ReadAll(local) == fixture.BytesOf(path));
    }
}

bool HasPartFiles(const fs::path& folder)
{
    std::error_code ec;
    for (const auto& item : fs::recursive_directory_iterator(folder, ec))
    {
        if (item.path().filename().native().find(L".part-") != std::wstring::npos)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("ImageTool: partitions")
{
    ToolFixture fixture("ToolPartitions");
    const TestToolResult result = TestToolRun::Run({"partitions", fixture.imagePath});
    CHECK(result.code == 0);
    CHECK(result.allJson);
    REQUIRE(result.lines.size() == 3);
    const auto& boot = result.lines[0];
    const auto& share = result.lines[1];
    CHECK(TestToolResult::Text(boot, "role") == "boot");
    CHECK(TestToolResult::Text(share, "role") == "share");
    CHECK(TestToolResult::Text(share, "fileSystem") == "ext4");
    CHECK(TestToolResult::Text(share, "typeGuid") == "0FC63DAF-8483-4772-8E79-3D69D8477DE4");
    CHECK(TestToolResult::Number(share, "start") == static_cast<long long>(fixture.image.Disk().shareOffset));
    CHECK(TestToolResult::Number(share, "size") == static_cast<long long>(fixture.image.Disk().shareLength));
    CHECK(TestToolResult::Number(boot, "start") == static_cast<long long>(fixture.image.Disk().bootOffset));
    CHECK(TestToolResult::Number(share, "index") == 1);
    CHECK(result.SummaryNumber("partitions") == 2);
    CHECK(result.SummaryNumber("failures") == 0);
    CHECK(result.err.empty());
}

TEST_CASE("ImageTool: list")
{
    ToolFixture fixture("ToolList");
    const TestShareTree& tree = fixture.image.Tree();

    SUBCASE("one folder")
    {
        const TestToolResult result = TestToolRun::Run({"list", fixture.imagePath, "/roms"});
        CHECK(result.code == 0);
        CHECK(result.allJson);
        std::set<std::string> names;
        for (const auto* line : result.AllWithKey("type"))
            names.insert(TestToolResult::Text(*line, "path"));
        CHECK(names.contains("/roms/snes"));
        CHECK(names.contains("/roms/empty.txt"));
        CHECK_FALSE(names.contains("/roms/snes/Example Quest.sfc"));
        CHECK(TestToolResult::Text(*result.ForPath("/roms/snes"), "type") == "dir");
        const auto* empty = result.ForPath("/roms/empty.txt");
        CHECK(TestToolResult::Text(*empty, "type") == "file");
        CHECK(TestToolResult::Number(*empty, "size") == 0);
        // with and without the leading slash, with backslashes
        // (without the elapsed time at the end, which differs from run to run)
        const std::string bare = TestToolRun::Run({"list", fixture.imagePath, "roms"}).out;
        REQUIRE(result.out.find("\"elapsedSeconds\"") != std::string::npos);
        CHECK(bare.substr(0, bare.find("\"elapsedSeconds\"")) == result.out.substr(0, result.out.find("\"elapsedSeconds\"")));
        CHECK(TestToolRun::Run({"list", fixture.imagePath, "\\roms\\"}).out.size() > 0);
    }

    SUBCASE("recursive, all of it")
    {
        const TestToolResult result = TestToolRun::Run({"list", fixture.imagePath, "/", "--recursive"});
        CHECK(result.code == 0);
        CHECK(result.allJson);
        std::set<std::string> files;
        long long dirs = 0;
        long long links = 0;
        for (const auto* line : result.AllWithKey("type"))
        {
            const std::string type = TestToolResult::Text(*line, "type");
            if (type == "file")
                files.insert(TestToolResult::Text(*line, "path"));
            else if (type == "dir")
                ++dirs;
            else if (type == "link")
                ++links;
        }
        std::set<std::string> expected;
        long long expectedLinks = 0;
        for (const std::string& path : FilePaths(tree))
            expected.insert(JsonLine::CleanUtf8(path));
        for (const TestShareEntry& entry : tree.Entries())
            expectedLinks += entry.isSymlink ? 1 : 0;
        CHECK(files == expected);
        CHECK(links == expectedLinks);
        CHECK(dirs == static_cast<long long>(DirectoryPaths(tree).size()));
        CHECK(result.SummaryNumber("files") == static_cast<long long>(expected.size()));
        CHECK(result.SummaryNumber("links") == expectedLinks);
        CHECK(result.SummaryNumber("dirs") == dirs);
        CHECK(result.SummaryNumber("failures") == 0);
        // a folder with 600 entries and one 14 levels deep
        CHECK(result.ForPath("/many/Entry 0599.txt") != nullptr);
        CHECK(result.ForPath("/deep/Level a/Level b/Level c/Level d/Level e/Level f/Level g/Level h/Level i/Level j/Level k/Level l/Level m/Bottom.txt") != nullptr);
        // sizes, and the sparse file with its holes
        CHECK(TestToolResult::Number(*result.ForPath("/roms/sparse/Sparse.bin"), "size") == 10 * 4096);
        CHECK(TestToolResult::Number(*result.ForPath("/roms/big/Large File.bin"), "size") == 1500000);
        // the last line is the summary
        CHECK(result.lines.back().Find("summary") != nullptr);
        CHECK(result.out.find('\r') == std::string::npos);
    }

    SUBCASE("links")
    {
        const TestToolResult result = TestToolRun::Run({"list", fixture.imagePath, "/links"});
        const auto* fast = result.ForPath("/links/fast");
        REQUIRE(fast != nullptr);
        CHECK(TestToolResult::Text(*fast, "type") == "link");
        CHECK(TestToolResult::Text(*fast, "target") == "../roms/snes/Example Quest.sfc");
        CHECK(TestToolResult::Text(*fast, "resolves") == "file");
        CHECK(TestToolResult::Number(*fast, "size") == static_cast<long long>(fixture.BytesOf("/roms/snes/Example Quest.sfc").size()));
        CHECK(TestToolResult::Text(*result.ForPath("/links/directory"), "resolves") == "dir");
        CHECK(TestToolResult::Text(*result.ForPath("/links/dangling"), "resolves") == "broken");
        CHECK(TestToolResult::Text(*result.ForPath("/links/loopA"), "resolves") == "loop");
        CHECK(TestToolResult::Text(*result.ForPath("/links/chain2"), "resolves") == "too-deep");
        // a link to a folder is not walked into
        const TestToolResult deep = TestToolRun::Run({"list", fixture.imagePath, "/links", "-r"});
        CHECK(deep.ForPath("/links/directory/Example Quest.sfc") == nullptr);
    }

    SUBCASE("include and exclude")
    {
        const TestToolResult zips = TestToolRun::Run({"list", fixture.imagePath, "/roms", "--recursive", "--include", "**/*.zip"});
        std::set<std::string> found;
        for (const auto* line : zips.AllWithKey("type"))
            found.insert(TestToolResult::Text(*line, "path"));
        CHECK(found == std::set<std::string>{"/roms/nes/Sample Game.zip", "/roms/zips/Broken.zip", "/roms/zips/One.zip", "/roms/zips/Two.zip", "/roms/zips/WithFolder.zip"});

        const TestToolResult noMedia = TestToolRun::Run({"list", fixture.imagePath, "/roms", "-r", "--exclude", "**/media", "--exclude", "**/images", "--exclude", "*.xml", "--exclude", "**/*.xml"});
        CHECK(noMedia.ForPath("/roms/nes/media") == nullptr);
        CHECK(noMedia.ForPath("/roms/nes/media/Sample Game.txt") == nullptr);
        CHECK(noMedia.ForPath("/roms/snes/images/Example Quest-image.png") == nullptr);
        CHECK(noMedia.ForPath("/roms/snes/gamelist.xml") == nullptr);
        CHECK(noMedia.ForPath("/roms/snes/Example Quest.sfc") != nullptr);

        // exclude wins over include
        const TestToolResult both = TestToolRun::Run({"list", fixture.imagePath, "/roms", "-r", "--include", "**/*.zip", "--exclude", "zips/**"});
        CHECK(both.ForPath("/roms/zips/One.zip") == nullptr);
        CHECK(both.ForPath("/roms/nes/Sample Game.zip") != nullptr);

        // patterns are relative to the listed folder
        const TestToolResult relative = TestToolRun::Run({"list", fixture.imagePath, "/roms/snes", "-r", "--include", "*.sfc"});
        CHECK(relative.ForPath("/roms/snes/Example Quest.sfc") != nullptr);
        CHECK(relative.ForPath("/roms/snes/gamelist.xml") == nullptr);
        CHECK(relative.SummaryNumber("files") == 2);
    }

    SUBCASE("a file, a missing path, a name that is not UTF-8")
    {
        const TestToolResult file = TestToolRun::Run({"list", fixture.imagePath, "/roms/snes/Example Quest.sfc"});
        CHECK(file.code == 0);
        CHECK(TestToolResult::Text(*file.WithKey("type"), "type") == "file");
        const TestToolResult missing = TestToolRun::Run({"list", fixture.imagePath, "/roms/nothing"});
        CHECK(missing.code == 1);
        CHECK(TestToolResult::Text(*missing.WithKey("error"), "path") == "/roms/nothing");
        CHECK(missing.SummaryNumber("failures") == 1);
        const TestToolResult odd = TestToolRun::Run({"list", fixture.imagePath, "/odd"});
        CHECK(odd.code == 0);
        CHECK(odd.allJson);
        CHECK(odd.ForPath("/odd/bad\xEF\xBF\xBD.bin") != nullptr);
        CHECK(odd.ForPath("/odd/say \"hi\" \xC3\xA9.txt") != nullptr);
        CHECK(odd.ForPath("/odd/tab\there.txt") != nullptr);
    }
}

TEST_CASE("ImageTool: the listing of 1 KB blocks and 64-bit descriptors is the same")
{
    ToolFixture a("ToolListA", 4096, false);
    ToolFixture b("ToolListB", 1024, true);
    const TestToolResult first = TestToolRun::Run({"list", a.imagePath, "/", "-r"});
    const TestToolResult second = TestToolRun::Run({"list", b.imagePath, "/", "-r"});
    CHECK(first.SummaryNumber("files") == second.SummaryNumber("files"));
    CHECK(first.SummaryNumber("bytes") + 0 > 0);
    // the sparse file is longer than the blocks of the second image
    CHECK(TestToolResult::Number(*second.ForPath("/roms/sparse/Sparse.bin"), "size") == 10 * 1024);
}

void CheckHashing(bool small)
{
    {
        ToolFixture fixture(small ? "ToolHashSmall" : "ToolHashBig", small ? 1024 : 4096, small);
        INFO(std::string(small ? "1 KB blocks, 64-bit" : "4 KB blocks"));

        // every file equals the hash of the bytes
        {
            std::vector<std::string> paths = {"hash", fixture.imagePath, "--raw"};
            const std::vector<std::string> files = FilePaths(fixture.image.Tree());
            for (const std::string& path : files)
                paths.push_back(path);
            const TestToolResult result = TestToolRun::Run(paths);
            CHECK(result.code == 0);
            CHECK(result.allJson);
            REQUIRE(result.SummaryNumber("files") == static_cast<long long>(files.size()));
            for (const std::string& path : files)
            {
                const auto* line = result.ForPath(JsonLine::CleanUtf8(path));
                INFO(path);
                if (line == nullptr)
                {
                    // the name that is not UTF-8 cannot be given as an argument by its bytes: it has U+FFFD in the output only
                    CHECK(path.find('\xFF') != std::string::npos);
                    continue;
                }
                const auto reference = Reference(fixture.BytesOf(path));
                CHECK(TestToolResult::Text(*line, "crc32") == reference.crc32);
                CHECK(TestToolResult::Text(*line, "md5") == reference.md5);
                CHECK(TestToolResult::Text(*line, "sha1") == reference.sha1);
                CHECK(TestToolResult::Number(*line, "size") == static_cast<long long>(reference.size));
                CHECK(TestToolResult::Text(*line, "hashed") == "file");
            }
        }

        // the one-file zip rule
        {
            const TestToolResult result = TestToolRun::Run({"hash", fixture.imagePath, "/roms/zips/One.zip", "/roms/zips/Two.zip", "/roms/zips/WithFolder.zip", "/roms/zips/Broken.zip", "/roms/nes/Sample Game.zip"});
            CHECK(result.code == 0);
            const auto* one = result.ForPath("/roms/zips/One.zip");
            REQUIRE(one != nullptr);
            CHECK(TestToolResult::Text(*one, "hashed") == "zip-entry");
            CHECK(TestToolResult::Text(*one, "entry") == "One Inside.sfc");
            const auto inside = Reference(TestBytes::Pattern(3000, 31));
            CHECK(TestToolResult::Text(*one, "crc32") == inside.crc32);
            CHECK(TestToolResult::Text(*one, "sha1") == inside.sha1);
            CHECK(TestToolResult::Number(*one, "size") == static_cast<long long>(fixture.BytesOf("/roms/zips/One.zip").size()));
            CHECK(TestToolResult::Number(*one, "entrySize") == 3000);

            const auto* folder = result.ForPath("/roms/zips/WithFolder.zip");
            CHECK(TestToolResult::Text(*folder, "hashed") == "zip-entry");
            CHECK(TestToolResult::Text(*folder, "entry") == "inside/Only.nes");
            // several entries, not a zip, a zip that cannot be read: the file itself
            for (const char* name : {"/roms/zips/Two.zip", "/roms/zips/Broken.zip", "/roms/nes/Sample Game.zip"})
            {
                const auto* line = result.ForPath(name);
                REQUIRE(line != nullptr);
                CHECK(TestToolResult::Text(*line, "hashed") == "file");
                CHECK(TestToolResult::Text(*line, "crc32") == Reference(fixture.BytesOf(name)).crc32);
            }
            CHECK(result.ForPath("/roms/zips/Broken.zip")->Find("problem") != nullptr);

            // --raw: always the file
            const TestToolResult raw = TestToolRun::Run({"hash", fixture.imagePath, "--raw", "/roms/zips/One.zip"});
            const auto* rawLine = raw.ForPath("/roms/zips/One.zip");
            CHECK(TestToolResult::Text(*rawLine, "hashed") == "file");
            CHECK(TestToolResult::Text(*rawLine, "crc32") == Reference(fixture.BytesOf("/roms/zips/One.zip")).crc32);
            CHECK(rawLine->Find("entry") == nullptr);
        }
    }
}

TEST_CASE("ImageTool: hash, 4 KB blocks")
{
    CheckHashing(false);
}

TEST_CASE("ImageTool: hash, 1 KB blocks and 64-bit descriptors")
{
    CheckHashing(true);
}

TEST_CASE("ImageTool: hash input, failures and links")
{
    ToolFixture fixture("ToolHashInput");
    const std::string a = "/roms/snes/Example Quest.sfc";
    const std::string b = "/roms/nes/Sample Game.nes";

    SUBCASE("list file and standard input")
    {
        TestFolder folder("ToolHashList");
        const fs::path list = folder.Path() / "wanted.txt";
        {
            std::ofstream out(list, std::ios::binary);
            out << "# wanted\n" << a << "\n\n" << b << "\r\n";
        }
        const TestToolResult fromFile = TestToolRun::Run({"hash", fixture.imagePath, "--from-list", Path8(list)});
        CHECK(fromFile.code == 0);
        CHECK(fromFile.SummaryNumber("files") == 2);
        CHECK(TestToolResult::Text(*fromFile.ForPath(b), "crc32") == Reference(fixture.BytesOf(b)).crc32);

        const TestToolResult fromStdin = TestToolRun::Run({"hash", fixture.imagePath, "-"}, "roms/snes/Example Quest.sfc\n/roms/nes/Sample Game.nes\n");
        CHECK(fromStdin.code == 0);
        CHECK(fromStdin.SummaryNumber("files") == 2);
        CHECK(TestToolResult::Text(*fromStdin.ForPath(a), "sha1") == Reference(fixture.BytesOf(a)).sha1);

        const TestToolResult noList = TestToolRun::Run({"hash", fixture.imagePath, "--from-list", Path8(folder.Path() / "missing.txt")});
        CHECK(noList.code == 2);
    }

    SUBCASE("a missing file and a folder are failures; the rest is done")
    {
        const TestToolResult result = TestToolRun::Run({"hash", fixture.imagePath, a, "/roms/missing.sfc", "/roms/snes", b});
        CHECK(result.code == 1);
        CHECK(result.SummaryNumber("files") == 2);
        CHECK(result.SummaryNumber("failures") == 2);
        CHECK(result.ForPath("/roms/missing.sfc")->Find("error") != nullptr);
        CHECK(result.ForPath("/roms/snes")->Find("error") != nullptr);
        CHECK(result.ForPath(a)->Find("crc32") != nullptr);
    }

    SUBCASE("a link is followed")
    {
        const TestToolResult result = TestToolRun::Run({"hash", fixture.imagePath, "/links/fast", "/links/dangling"});
        CHECK(result.code == 1);
        CHECK(TestToolResult::Text(*result.ForPath("/links/fast"), "crc32") == Reference(fixture.BytesOf(a)).crc32);
        CHECK(result.ForPath("/links/dangling")->Find("error") != nullptr);
    }
}

TEST_CASE("ImageTool: cat")
{
    ToolFixture fixture("ToolCat");
    for (const char* path : {"/roms/big/Large File.bin", "/roms/fragmented/Scattered.bin", "/roms/sparse/Sparse.bin", "/roms/blocks/Empty.bin", "/roms/snes/Example Quest.sfc", "/links/fast"})
    {
        const TestToolResult result = TestToolRun::Run({"cat", fixture.imagePath, path});
        INFO(path);
        CHECK(result.code == 0);
        const std::string& real = std::string(path) == "/links/fast" ? "/roms/snes/Example Quest.sfc" : std::string(path);
        const std::vector<std::byte>& expected = fixture.BytesOf(real);
        REQUIRE(result.out.size() == expected.size());
        CHECK(std::memcmp(result.out.data(), expected.data(), expected.size()) == 0);
        CHECK(result.err.empty());
    }
    const TestToolResult missing = TestToolRun::Run({"cat", fixture.imagePath, "/roms/missing.bin"});
    CHECK(missing.code == 1);
    CHECK(missing.out.empty());
    CHECK(missing.err.find("/roms/missing.bin") != std::string::npos);
    const TestToolResult folder = TestToolRun::Run({"cat", fixture.imagePath, "/roms"});
    CHECK(folder.code == 1);
    CHECK(folder.out.empty());
}

TEST_CASE("ImageTool: extract keeps the structure and the bytes")
{
    ToolFixture fixture("ToolExtract");
    TestFolder target("ToolExtractTo");
    const std::vector<std::string> files = FilePaths(fixture.image.Tree());

    SUBCASE("every file, byte for byte")
    {
        std::vector<std::string> arguments = {"extract", fixture.imagePath, "--to", Path8(target.Path())};
        std::vector<std::string> wanted;
        for (const std::string& path : files)
        {
            // the name that is not UTF-8 cannot be given
            if (path.find('\xFF') == std::string::npos)
                wanted.push_back(path);
        }
        const TestToolResult result = TestToolRun::Run(Join(arguments, wanted));
        CHECK(result.code == 0);
        CHECK(result.allJson);
        CHECK(result.SummaryNumber("copied") == static_cast<long long>(wanted.size()));
        CHECK(result.SummaryNumber("failures") == 0);
        CheckExtracted(fixture, target.Path(), "", wanted);
        CHECK_FALSE(HasPartFiles(target.Path()));

        const auto* line = result.ForPath("/roms/fragmented/Scattered.bin");
        REQUIRE(line != nullptr);
        const auto reference = Reference(fixture.BytesOf("/roms/fragmented/Scattered.bin"));
        CHECK(TestToolResult::Text(*line, "status") == "copied");
        CHECK(TestToolResult::Text(*line, "crc32") == reference.crc32);
        CHECK(TestToolResult::Text(*line, "md5") == reference.md5);
        CHECK(TestToolResult::Text(*line, "sha1") == reference.sha1);
        CHECK(TestToolResult::Number(*line, "size") == static_cast<long long>(reference.size));
        CHECK(line->Find("seconds") != nullptr);
        CHECK(fs::path(TestToolResult::Text(*line, "destination")) == target.Path() / "roms" / "fragmented" / "Scattered.bin");

        // names that are not usable here are replaced and said so
        const auto* colon = result.ForPath("/odd/colon: star*.txt");
        REQUIRE(colon != nullptr);
        CHECK(fs::path(TestToolResult::Text(*colon, "destination")).filename() == fs::path("colon_ star_.txt"));
        CHECK(colon->Find("renamed") != nullptr);
        CHECK(fs::path(TestToolResult::Text(*result.ForPath("/odd/CON.txt"), "destination")).filename() == fs::path("_CON.txt"));
        CHECK(fs::path(TestToolResult::Text(*result.ForPath("/odd/dots.."), "destination")).filename() == fs::path("dots._"));
        CHECK(result.ForPath("/roms/snes/Example Quest.sfc")->Find("renamed") == nullptr);
    }

    SUBCASE("a link to a file is extracted as that file")
    {
        const TestToolResult result = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path()), "/links/fast", "/links/dangling", "/links/directory"});
        CHECK(result.code == 1);
        const auto* fast = result.ForPath("/links/fast");
        CHECK(TestToolResult::Text(*fast, "status") == "copied");
        CHECK(TestToolResult::Text(*fast, "link") == "../roms/snes/Example Quest.sfc");
        CHECK(ReadAll(target.Path() / "links" / "fast") == fixture.BytesOf("/roms/snes/Example Quest.sfc"));
        CHECK(TestToolResult::Text(*result.ForPath("/links/dangling"), "status") == "error");
        CHECK(TestToolResult::Text(*result.ForPath("/links/directory"), "status") == "error");
        CHECK(result.SummaryNumber("copied") == 1);
        CHECK(result.SummaryNumber("failures") == 2);
    }

    SUBCASE("flat and strip")
    {
        const TestToolResult flat = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path() / "flat"), "--flat", "/roms/snes/Example Quest.sfc", "/roms/nes/Sample Game.nes"});
        CHECK(flat.code == 0);
        CHECK(ReadAll(target.Path() / "flat" / "Example Quest.sfc") == fixture.BytesOf("/roms/snes/Example Quest.sfc"));
        CHECK(ReadAll(target.Path() / "flat" / "Sample Game.nes") == fixture.BytesOf("/roms/nes/Sample Game.nes"));

        const TestToolResult strip = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path() / "strip"), "--strip", "1", "/roms/snes/Example Quest.sfc", "/roms/empty.txt"});
        CHECK(strip.code == 0);
        CHECK(ReadAll(target.Path() / "strip" / "snes" / "Example Quest.sfc") == fixture.BytesOf("/roms/snes/Example Quest.sfc"));
        CHECK(fs::exists(target.Path() / "strip" / "empty.txt"));
        CHECK(fs::file_size(target.Path() / "strip" / "empty.txt") == 0);

        // two files with the same name in one flat folder: the second is a conflict, nothing is lost
        const TestToolResult clash = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path() / "clash"), "--flat", "/roms/a/Same.bin", "/roms/b/Same.bin"});
        CHECK(clash.code == 1);
        CHECK(TestToolResult::Text(*clash.WithKey("status", 0), "status") == "copied");
        CHECK(TestToolResult::Text(*clash.WithKey("status", 1), "status") == "conflict");
        CHECK(ReadAll(target.Path() / "clash" / "Same.bin") == fixture.BytesOf("/roms/a/Same.bin"));
        const TestToolResult tooDeep = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path() / "x"), "--strip", "5", "/roms/snes/Example Quest.sfc"});
        CHECK(tooDeep.code == 1);
        CHECK(tooDeep.ForPath("/roms/snes/Example Quest.sfc")->Find("error") != nullptr);
    }

    SUBCASE("list file and standard input")
    {
        TestFolder listFolder("ToolExtractList");
        const fs::path list = listFolder.Path() / "wanted.txt";
        {
            std::ofstream out(list, std::ios::binary);
            out << "# two games\n/roms/snes/Example Quest.sfc\n\n/roms/nes/Sample Game.nes\n";
        }
        const TestToolResult fromFile = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path() / "a"), "--from-list", Path8(list)});
        CHECK(fromFile.code == 0);
        CHECK(fromFile.SummaryNumber("copied") == 2);
        CHECK(ReadAll(target.Path() / "a" / "roms" / "nes" / "Sample Game.nes") == fixture.BytesOf("/roms/nes/Sample Game.nes"));

        const TestToolResult fromStdin = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path() / "b"), "-"}, "/roms/snes/Example Quest.sfc\r\n/roms/nes/Sample Game.nes\r\n");
        CHECK(fromStdin.code == 0);
        CHECK(fromStdin.SummaryNumber("copied") == 2);
        CHECK(ReadAll(target.Path() / "b" / "roms" / "snes" / "Example Quest.sfc") == fixture.BytesOf("/roms/snes/Example Quest.sfc"));
    }

    SUBCASE("a missing file and a folder fail, the rest is copied")
    {
        const TestToolResult result = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path()), "/roms/nes/Sample Game.nes", "/roms/missing.sfc", "/roms/snes", "/roms/snes/Example Quest.sfc"});
        CHECK(result.code == 1);
        CHECK(result.SummaryNumber("copied") == 2);
        CHECK(result.SummaryNumber("failures") == 2);
        CHECK(TestToolResult::Text(*result.ForPath("/roms/missing.sfc"), "status") == "error");
        CHECK(TestToolResult::Text(*result.ForPath("/roms/snes"), "error").find("extract-tree") != std::string::npos);
    }
}

TEST_CASE("ImageTool: extract resumes, never overwrites, never leaves partial files")
{
    ToolFixture fixture("ToolResume");
    TestFolder target("ToolResumeTo");
    const std::string a = "/roms/snes/Example Quest.sfc";
    const std::string b = "/roms/big/Large File.bin";
    const fs::path aLocal = target.Path() / "roms" / "snes" / "Example Quest.sfc";
    const fs::path bLocal = target.Path() / "roms" / "big" / "Large File.bin";
    const std::vector<std::string> command = {"extract", fixture.imagePath, "--to", Path8(target.Path()), a, b};

    const TestToolResult first = TestToolRun::Run(command);
    CHECK(first.code == 0);
    CHECK(first.SummaryNumber("copied") == 2);

    SUBCASE("a second run copies nothing")
    {
        const auto writeTime = fs::last_write_time(aLocal);
        const TestToolResult second = TestToolRun::Run(command);
        CHECK(second.code == 0);
        CHECK(second.SummaryNumber("copied") == 0);
        CHECK(second.SummaryNumber("present") == 2);
        CHECK(TestToolResult::Text(*second.ForPath(a), "status") == "present");
        CHECK(TestToolResult::Text(*second.ForPath(a), "crc32") == Reference(fixture.BytesOf(a)).crc32);
        CHECK(fs::last_write_time(aLocal) == writeTime);
    }

    SUBCASE("an interrupted run: one file missing is the only one copied")
    {
        fs::remove(bLocal);
        const TestToolResult second = TestToolRun::Run(command);
        CHECK(second.code == 0);
        CHECK(second.SummaryNumber("copied") == 1);
        CHECK(second.SummaryNumber("present") == 1);
        CHECK(TestToolResult::Text(*second.ForPath(b), "status") == "copied");
        CHECK(ReadAll(bLocal) == fixture.BytesOf(b));
    }

    SUBCASE("another size is a conflict and the file is not touched")
    {
        {
            std::ofstream out(aLocal, std::ios::binary | std::ios::trunc);
            out << "my own version";
        }
        const TestToolResult second = TestToolRun::Run(command);
        CHECK(second.code == 1);
        CHECK(TestToolResult::Text(*second.ForPath(a), "status") == "conflict");
        CHECK(second.ForPath(a)->Find("error") != nullptr);
        CHECK(second.SummaryNumber("conflicts") == 1);
        CHECK(second.SummaryNumber("failures") == 1);
        CHECK(second.SummaryNumber("present") == 1);
        CHECK(TestToolResult::Text(*second.ForPath(a), "status") == "conflict");
        CHECK(ReadAll(aLocal) == TestBytes::FromText("my own version"));
        CHECK_FALSE(HasPartFiles(target.Path()));
    }

    SUBCASE("the same size with other content is a conflict too")
    {
        std::vector<std::byte> other = fixture.BytesOf(b);
        other[1000] = static_cast<std::byte>(~static_cast<unsigned>(other[1000]));
        TestDiskImage::WriteFile(bLocal, other);
        const TestToolResult second = TestToolRun::Run(command);
        CHECK(second.code == 1);
        CHECK(TestToolResult::Text(*second.ForPath(b), "status") == "conflict");
        CHECK(ReadAll(bLocal) == other);
        // the line says what the image has
        CHECK(TestToolResult::Text(*second.ForPath(b), "crc32") == Reference(fixture.BytesOf(b)).crc32);
    }

    SUBCASE("a folder where the file should be")
    {
        fs::remove(aLocal);
        fs::create_directories(aLocal);
        const TestToolResult second = TestToolRun::Run(command);
        CHECK(second.code == 1);
        CHECK(TestToolResult::Text(*second.ForPath(a), "status") == "conflict");
        CHECK(fs::is_directory(aLocal));
    }
}

namespace
{

// A source with one file whose reader sets the cancel flag at its second read (Ctrl+C in the middle of a file).
class CancellingSource : public FileSource
{
public:
    CancellingSource(std::atomic<bool>& cancel, std::uint64_t size) : m_cancel(cancel), m_bytes(TestBytes::Pattern(static_cast<std::size_t>(size), 77)) {}

    std::string Describe() const override { return "a test source"; }
    std::expected<FileEntry, GenericData::Error> Stat(std::string_view) const override
    {
        FileEntry entry;
        entry.name = "Big.bin";
        entry.kind = FileKind::File;
        entry.size = m_bytes.size();
        return entry;
    }
    std::expected<std::vector<FileEntry>, GenericData::Error> ListDirectory(std::string_view) const override { return std::vector<FileEntry>(); }
    std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> OpenFile(std::string_view) const override
    {
        return std::unique_ptr<GenericData::IReadSource>(new Reader(*this));
    }

    const std::vector<std::byte>& Bytes() const { return m_bytes; }

private:
    class Reader : public GenericData::IReadSource
    {
    public:
        explicit Reader(const CancellingSource& owner) : m_owner(owner) {}
        std::uint64_t Size() const override { return m_owner.m_bytes.size(); }
        std::expected<std::size_t, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> buffer) override
        {
            if (++m_reads == 2)
                m_owner.m_cancel.store(true);
            const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), m_owner.m_bytes.size() - offset));
            std::copy_n(m_owner.m_bytes.begin() + static_cast<std::ptrdiff_t>(offset), count, buffer.begin());
            return count;
        }

    private:
        const CancellingSource& m_owner;
        int m_reads = 0;
    };

    std::atomic<bool>& m_cancel;
    std::vector<std::byte> m_bytes;
};

} // namespace

TEST_CASE("ImageTool: Ctrl+C leaves no partial file")
{
    TestFolder target("ToolCancel");
    std::atomic<bool> cancel{false};
    // 9 MB: three blocks of 4 MB, the flag is set while the second is read.
    CancellingSource source(cancel, 9ull * 1024 * 1024);
    const fs::path destination = target.Path() / "sub" / "Big.bin";
    const ExtractOutcome outcome = FileExtractor::Extract(source, "/Big.bin", destination, target.Path() / "not-an-image.img", &cancel, nullptr);
    CHECK(outcome.status == ExtractStatus::Cancelled);
    CHECK_FALSE(fs::exists(destination));
    CHECK_FALSE(HasPartFiles(target.Path()));

    // The same without the flag: the file is complete and the same.
    cancel = false;
    CancellingSource complete(cancel, 9ull * 1024 * 1024);
    const ExtractOutcome again = FileExtractor::Extract(complete, "/Big.bin", destination, target.Path() / "not-an-image.img", nullptr, nullptr);
    CHECK(again.status == ExtractStatus::Copied);
    CHECK(ReadAll(destination) == complete.Bytes());
    CHECK(again.hashes.sha1 == Reference(complete.Bytes()).sha1);
}

TEST_CASE("ImageTool: a cancelled run ends with a summary and exit code 1")
{
    ToolFixture fixture("ToolCancelRun");
    TestFolder target("ToolCancelRunTo");
    std::atomic<bool> cancel{true};
    const TestToolResult result = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(target.Path()), "/roms/snes/Example Quest.sfc", "/roms/nes/Sample Game.nes"}, {}, &cancel);
    CHECK(result.code == 1);
    CHECK(result.allJson);
    CHECK(result.SummaryNumber("copied") == 0);
    CHECK(result.Summary()->Find("cancelled")->AsBool());
    CHECK_FALSE(HasPartFiles(target.Path()));
    CHECK_FALSE(fs::exists(target.Path() / "roms" / "snes" / "Example Quest.sfc"));
    const TestToolResult list = TestToolRun::Run({"list", fixture.imagePath, "/", "-r"}, {}, &cancel);
    CHECK(list.code == 1);
    CHECK(list.Summary()->Find("cancelled")->AsBool());
    const TestToolResult hash = TestToolRun::Run({"hash", fixture.imagePath, "/roms/snes/Example Quest.sfc"}, {}, &cancel);
    CHECK(hash.code == 1);
}

TEST_CASE("ImageTool: extract never writes to the image")
{
    ToolFixture fixture("ToolReadOnly");
    const std::vector<std::byte> before = ReadAll(fixture.image.ImagePath());
    // The target is the image itself
    const TestToolResult asImage = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(fixture.image.ImagePath().parent_path()), "--flat", "/roms/snes/Example Quest.sfc"});
    CHECK(asImage.code == 0);
    CHECK(ReadAll(fixture.image.ImagePath()) == before);

    // A destination that is the image file is refused (--flat of a file named like the image would be the only way: use the extractor)
    {
        TestFolder folder("ToolReadOnly2");
        std::atomic<bool> cancel{false};
        CancellingSource source(cancel, 1000);
        const fs::path image = folder.Path() / "Test.img";
        TestDiskImage::WriteFile(image, TestBytes::FromText("not really an image"));
        const ExtractOutcome outcome = FileExtractor::Extract(source, "/x", image, image, nullptr, nullptr);
        CHECK(outcome.status == ExtractStatus::Error);
        CHECK(ReadAll(image) == TestBytes::FromText("not really an image"));
    }
    CHECK(ReadAll(fixture.image.ImagePath()) == before);
}

TEST_CASE("ImageTool: extract-tree")
{
    ToolFixture fixture("ToolTree");
    TestFolder target("ToolTreeTo");

    SUBCASE("a folder with its structure from the folder's own name")
    {
        const TestToolResult result = TestToolRun::Run({"extract-tree", fixture.imagePath, "/roms/nes", "--to", Path8(target.Path())});
        CHECK(result.code == 0);
        CHECK(result.allJson);
        std::vector<std::string> expected;
        for (const std::string& path : FilePaths(fixture.image.Tree()))
        {
            if (path.starts_with("/roms/nes/"))
                expected.push_back(path);
        }
        REQUIRE(expected.size() == 3);
        CHECK(result.SummaryNumber("copied") == 3);
        CheckExtracted(fixture, target.Path() / "nes", "/roms/nes/", expected);
        CHECK(fs::exists(target.Path() / "nes" / "media" / "Sample Game.txt"));
        CHECK_FALSE(fs::exists(target.Path() / "roms"));
        CHECK(fs::path(DestinationOf(result, "/roms/nes/media/Sample Game.txt")) == target.Path() / "nes" / "media" / "Sample Game.txt");
    }

    SUBCASE("patterns")
    {
        const TestToolResult result = TestToolRun::Run({"extract-tree", fixture.imagePath, "/roms/snes", "--to", Path8(target.Path()), "--exclude", "**/images", "--exclude", "*.xml"});
        CHECK(result.code == 0);
        CHECK(result.SummaryNumber("copied") == 2);
        CHECK(fs::exists(target.Path() / "snes" / "Example Quest.sfc"));
        CHECK_FALSE(fs::exists(target.Path() / "snes" / "images"));
        CHECK_FALSE(fs::exists(target.Path() / "snes" / "gamelist.xml"));

        const TestToolResult only = TestToolRun::Run({"extract-tree", fixture.imagePath, "/roms", "--to", Path8(target.Path() / "zips"), "--include", "**/*.zip"});
        CHECK(only.code == 0);
        CHECK(only.SummaryNumber("copied") == 5);
        CHECK(fs::exists(target.Path() / "zips" / "roms" / "zips" / "One.zip"));
        CHECK(fs::exists(target.Path() / "zips" / "roms" / "nes" / "Sample Game.zip"));
    }

    SUBCASE("resume, and links")
    {
        const std::vector<std::string> command = {"extract-tree", fixture.imagePath, "/links", "--to", Path8(target.Path())};
        const TestToolResult first = TestToolRun::Run(command);
        // links to files are copied; links to folders, broken ones, loops are skipped or fail the file, never walked into
        CHECK(first.code == 0);
        CHECK(TestToolResult::Text(*first.ForPath("/links/fast"), "status") == "copied");
        CHECK(TestToolResult::Text(*first.ForPath("/links/directory"), "status") == "skipped");
        CHECK(TestToolResult::Text(*first.ForPath("/links/dangling"), "status") == "skipped");
        CHECK(ReadAll(target.Path() / "links" / "fast") == fixture.BytesOf("/roms/snes/Example Quest.sfc"));
        CHECK(first.SummaryNumber("skipped") > 0);
        const TestToolResult second = TestToolRun::Run(command);
        CHECK(second.code == 0);
        CHECK(second.SummaryNumber("copied") == 0);
        CHECK(second.SummaryNumber("present") == first.SummaryNumber("copied"));
    }

    SUBCASE("a file, a missing folder")
    {
        CHECK(TestToolRun::Run({"extract-tree", fixture.imagePath, "/roms/empty.txt", "--to", Path8(target.Path())}).code == 1);
        CHECK(TestToolRun::Run({"extract-tree", fixture.imagePath, "/roms/missing", "--to", Path8(target.Path())}).code == 1);
        CHECK_FALSE(fs::exists(target.Path() / "missing"));
    }

    SUBCASE("a folder with 600 entries")
    {
        const TestToolResult result = TestToolRun::Run({"extract-tree", fixture.imagePath, "/many", "--to", Path8(target.Path())});
        CHECK(result.code == 0);
        CHECK(result.SummaryNumber("copied") == 600);
        CHECK(fs::exists(target.Path() / "many" / "Entry 0599.txt"));
    }
}

TEST_CASE("ImageTool: destination paths of more than 260 characters")
{
    ToolFixture fixture("ToolLongPath");
    TestFolder target("ToolLongPathTo");
    fs::path deep = target.Path();
    while (Path8(deep).size() < 280)
        deep /= "A folder with a rather long name";
    // remove_all of the test folder cannot remove paths this long (it did not in an earlier run): clear the first folder with the
    // prefix that lifts the limit, before and after.
#ifdef _WIN32
    const fs::path first = fs::path(L"\\\\?\\" + (target.Path() / "A folder with a rather long name").native());
    std::error_code removed;
    fs::remove_all(first, removed);
#endif
    const TestToolResult result = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(deep), "--flat", "/roms/snes/Example Quest.sfc"});
    CHECK(result.code == 0);
    CHECK(result.SummaryNumber("copied") == 1);
    const fs::path written = ExtractDestination::ForFileFunctions(deep / "Example Quest.sfc");
    CHECK(ReadAll(written) == fixture.BytesOf("/roms/snes/Example Quest.sfc"));
    const TestToolResult again = TestToolRun::Run({"extract", fixture.imagePath, "--to", Path8(deep), "--flat", "/roms/snes/Example Quest.sfc"});
    CHECK(again.SummaryNumber("present") == 1);
#ifdef _WIN32
    fs::remove_all(first, removed);
#endif
}

TEST_CASE("ImageTool: a damaged or missing image")
{
    ToolFixture fixture("ToolDamaged");
    TestFolder target("ToolDamagedTo");

    SUBCASE("not there")
    {
        const std::string missing = Path8(target.Path() / "missing.img");
        for (const char* command : {"partitions", "list", "hash", "cat", "extract", "extract-tree"})
        {
            std::vector<std::string> arguments = {command, missing};
            if (std::string(command) != "partitions")
                arguments.push_back("/roms");
            if (std::string(command) == "extract" || std::string(command) == "extract-tree")
            {
                arguments.push_back("--to");
                arguments.push_back(Path8(target.Path() / "out"));
            }
            const TestToolResult result = TestToolRun::Run(arguments);
            INFO(command);
            CHECK(result.code == 3);
            CHECK_FALSE(result.err.empty());
            if (std::string(command) != "cat")
            {
                CHECK(result.allJson);
                REQUIRE(result.WithKey("error") != nullptr);
            }
            CHECK_FALSE(fs::exists(target.Path() / "out"));
        }
    }

    SUBCASE("not a disk image")
    {
        const fs::path junk = target.Path() / "junk.img";
        TestDiskImage::WriteFile(junk, TestBytes::Pattern(100000, 5));
        CHECK(TestToolRun::Run({"partitions", Path8(junk)}).code == 3);
        CHECK(TestToolRun::Run({"list", Path8(junk), "/"}).code == 3);
    }

    SUBCASE("a damaged table, a truncated image")
    {
        std::vector<std::byte> bytes = fixture.image.Disk().bytes;
        // both GPT headers: the signature
        bytes[512] = std::byte{'X'};
        bytes[fixture.image.Disk().backupHeaderOffset] = std::byte{'X'};
        const fs::path damaged = fixture.image.WriteVariant("Damaged.img", bytes);
        const TestToolResult result = TestToolRun::Run({"list", Path8(damaged), "/"});
        CHECK(result.code == 3);
        CHECK(result.allJson);

        std::vector<std::byte> cut = fixture.image.Disk().bytes;
        cut.resize(fixture.image.Disk().shareOffset + 100000);
        const fs::path truncated = fixture.image.WriteVariant("Truncated.img", cut);
        CHECK(TestToolRun::Run({"hash", Path8(truncated), "/roms/snes/Example Quest.sfc"}).code == 3);
    }

    SUBCASE("a damaged file: that file fails, the rest goes on")
    {
        // Damage the extent tree of one file's inode (its first four bytes are the extent header's magic).
        std::vector<std::byte> bytes = fixture.image.Disk().bytes;
        const std::uint64_t inode = fixture.image.Disk().shareOffset + fixture.image.Ext4().InodeOffset("/roms/nes/Sample Game.nes");
        bytes[inode + 0x28] = std::byte{0};
        bytes[inode + 0x29] = std::byte{0};
        const fs::path damaged = fixture.image.WriteVariant("DamagedFile.img", bytes);
        const TestToolResult result = TestToolRun::Run({"hash", Path8(damaged), "/roms/nes/Sample Game.nes", "/roms/snes/Example Quest.sfc"});
        CHECK(result.code == 1);
        CHECK(result.ForPath("/roms/nes/Sample Game.nes")->Find("error") != nullptr);
        CHECK(result.ForPath("/roms/snes/Example Quest.sfc")->Find("crc32") != nullptr);
        CHECK(result.SummaryNumber("failures") == 1);
        const TestToolResult extract = TestToolRun::Run({"extract", Path8(damaged), "--to", Path8(target.Path() / "out"), "/roms/nes/Sample Game.nes", "/roms/snes/Example Quest.sfc"});
        CHECK(extract.code == 1);
        CHECK(TestToolResult::Text(*extract.ForPath("/roms/nes/Sample Game.nes"), "status") == "error");
        CHECK(TestToolResult::Text(*extract.ForPath("/roms/snes/Example Quest.sfc"), "status") == "copied");
        CHECK_FALSE(fs::exists(target.Path() / "out" / "roms" / "nes" / "Sample Game.nes"));
        CHECK_FALSE(HasPartFiles(target.Path()));
    }
}

TEST_CASE("ImageTool: help, version and usage errors")
{
    const TestToolResult help = TestToolRun::Run({"help"});
    CHECK(help.code == 0);
    for (const char* command : {"partitions", "list", "hash", "cat", "extract", "extract-tree", "merge-plan", "merge-apply", "--dry-run", "--from-list", "--flat", "--strip", "--raw", "--quiet", "Exit codes"})
        CHECK(help.out.find(command) != std::string::npos);
    CHECK(help.out.find("D:\\Example\\batocera.img") != std::string::npos);

    const TestToolResult version = TestToolRun::Run({"--version"});
    CHECK(version.code == 0);
    REQUIRE(version.allJson);
    CHECK(TestToolResult::Text(version.lines.at(0), "version") == "1.0.0");

    const TestToolResult none = TestToolRun::Run({});
    CHECK(none.code == 2);
    const TestToolResult unknown = TestToolRun::Run({"frobnicate", "x.img"});
    CHECK(unknown.code == 2);
    CHECK(unknown.allJson);
    CHECK(TestToolResult::Number(unknown.lines.at(0), "code") == 2);
    CHECK_FALSE(unknown.err.empty());
}
