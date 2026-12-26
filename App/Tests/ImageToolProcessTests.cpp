// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Path.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestImageFixture.h"
#include "Support/TestToolRun.h"

using namespace RetroManagerTests;
namespace fs = std::filesystem;

// These run the built RetroImageTool.exe as a process: what the in-process tests cannot show (exit code of the process, the two
// output streams apart, UTF-16 arguments, standard input, binary standard output).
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

std::string Path8(const fs::path& path)
{
    return GenericData::Path::ToNativeUtf8(path);
}

} // namespace

TEST_CASE("ImageTool process: exit codes and the two streams")
{
    TestImageFixture fixture("ToolProcess", 4096);
    const std::string image = Path8(fixture.ImagePath());

    const TestToolResult help = TestToolRun::RunProcess({"help"});
    CHECK(help.code == 0);
    CHECK(help.out.find("extract-tree") != std::string::npos);
    CHECK(help.err.empty());

    const TestToolResult partitions = TestToolRun::RunProcess({"partitions", image});
    CHECK(partitions.code == 0);
    CHECK(partitions.allJson);
    CHECK(partitions.lines.size() == 3);
    CHECK(partitions.err.empty());

    const TestToolResult list = TestToolRun::RunProcess({"list", image, "/roms", "--recursive"});
    CHECK(list.code == 0);
    CHECK(list.allJson);
    CHECK(list.out.find('\r') == std::string::npos);
    CHECK(list.err.empty());
    CHECK(list.SummaryNumber("failures") == 0);

    const TestToolResult usage = TestToolRun::RunProcess({"list"});
    CHECK(usage.code == 2);
    CHECK(usage.allJson);
    CHECK_FALSE(usage.err.empty());
    CHECK(TestToolRun::RunProcess({}).code == 2);

    const TestToolResult noImage = TestToolRun::RunProcess({"list", Path8(fixture.FolderPath() / "missing.img"), "/"});
    CHECK(noImage.code == 3);
    CHECK(noImage.allJson);
    CHECK_FALSE(noImage.err.empty());

    const TestToolResult someFailed = TestToolRun::RunProcess({"hash", image, "/roms/snes/Example Quest.sfc", "/roms/missing"});
    CHECK(someFailed.code == 1);
    CHECK(someFailed.SummaryNumber("failures") == 1);
}

TEST_CASE("ImageTool process: cat writes the bytes unchanged")
{
    TestImageFixture fixture("ToolProcessCat", 4096);
    const std::string image = Path8(fixture.ImagePath());
    // The files of the test tree hold every byte value, among them 0x0A, 0x0D and 0x1A: no line end or end-of-file translation.
    for (const char* path : {"/roms/big/Large File.bin", "/roms/nes/Sample Game.nes"})
    {
        const TestToolResult result = TestToolRun::RunProcess({"cat", image, path});
        const std::vector<std::byte>& expected = fixture.Tree().Find(path)->bytes;
        INFO(path);
        CHECK(result.code == 0);
        REQUIRE(result.out.size() == expected.size());
        CHECK(std::memcmp(result.out.data(), expected.data(), expected.size()) == 0);
        CHECK(result.err.empty());
    }
}

TEST_CASE("ImageTool process: extract with a list on standard input, resume, and non-ASCII names")
{
    TestImageFixture fixture("ToolProcessExtract", 4096);
    TestFolder target("ToolProcessExtractTo");
    const std::string image = Path8(fixture.ImagePath());
    const fs::path destination = target.Path() / GenericData::Path::FromUtf8("Collection \xC3\xA9\xE3\x82\xB2");
    const std::string accented = "/roms/snes/Caf\xC3\xA9 D\xC3\xA9j\xC3\xA0 Vu \xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0.sfc";
    const std::string input = std::string("# made-up list\r\n") + accented + "\r\n/roms/nes/Sample Game.nes\r\n";

    // Without --quiet: a short run prints no progress and the streams stay clean.
    const TestToolResult first = TestToolRun::RunProcess({"extract", image, "--to", Path8(destination), "-"}, input);
    CHECK(first.code == 0);
    CHECK(first.allJson);
    CHECK(first.SummaryNumber("copied") == 2);
    const fs::path written = destination / "roms" / "snes" / GenericData::Path::FromUtf8(accented.substr(std::string("/roms/snes/").size()));
    REQUIRE(fs::exists(written));
    CHECK(ReadAll(written) == fixture.Tree().Find(accented)->bytes);
    CHECK(TestToolResult::Text(*first.ForPath(accented), "status") == "copied");
    CHECK(first.err.empty());

    const TestToolResult second = TestToolRun::RunProcess({"extract", image, "--to", Path8(destination), "-", "--quiet"}, input);
    CHECK(second.code == 0);
    CHECK(second.SummaryNumber("copied") == 0);
    CHECK(second.SummaryNumber("present") == 2);
    CHECK(TestToolResult::Text(*second.ForPath(accented), "status") == "present");

    const TestToolResult version = TestToolRun::RunProcess({"--version"});
    CHECK(version.code == 0);
    CHECK(version.allJson);
}

// With the environment variable RETRO_IMAGE_TOOL_STATIC_EXE naming the exe built by the preset Win64-Release-Static, that exe is copied
// alone into an empty folder and run there (help, partitions, list, hash of a made-up image). Without it there is nothing to check.
TEST_CASE("ImageTool process: the static exe runs alone in an empty folder")
{
    std::string staticExe;
#ifdef _WIN32
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, "RETRO_IMAGE_TOOL_STATIC_EXE") == 0 && value != nullptr)
    {
        staticExe = value;
        std::free(value);
    }
#endif
    if (staticExe.empty() || !fs::exists(staticExe))
    {
        MESSAGE("RETRO_IMAGE_TOOL_STATIC_EXE is not set: skipped");
        return;
    }
    TestFolder empty("ToolStaticAlone");
    const fs::path copy = empty.Path() / "RetroImageTool.exe";
    fs::copy_file(staticExe, copy);
    TestImageFixture fixture("ToolStaticImage", 4096);
    const std::string image = Path8(fixture.ImagePath());
    const std::string exe = Path8(copy);

    CHECK(TestToolRun::RunProcess({"help"}, {}, exe).code == 0);
    const TestToolResult partitions = TestToolRun::RunProcess({"partitions", image}, {}, exe);
    CHECK(partitions.code == 0);
    CHECK(partitions.lines.size() == 3);
    const TestToolResult hash = TestToolRun::RunProcess({"hash", image, "/roms/snes/Example Quest.sfc"}, {}, exe);
    CHECK(hash.code == 0);
    CHECK(hash.SummaryNumber("files") == 1);
    const TestToolResult extract = TestToolRun::RunProcess({"extract", image, "--to", Path8(empty.Path() / "out"), "/roms/snes/Example Quest.sfc"}, {}, exe);
    CHECK(extract.code == 0);
    CHECK(ReadAll(empty.Path() / "out" / "roms" / "snes" / "Example Quest.sfc") == fixture.Tree().Find("/roms/snes/Example Quest.sfc")->bytes);
}
