// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Browser/BrowserEntryOrder.h"
#include "Browser/BrowserFormat.h"
#include "Browser/BrowserPreviewTask.h"
#include "Browser/BrowserSearch.h"
#include "Browser/DirectoryExporter.h"
#include "Browser/ExportDestination.h"
#include "Browser/ExportNames.h"
#include "Browser/FileExporter.h"
#include "Browser/PartitionBarLayout.h"
#include "Browser/PreviewClassifier.h"
#include "Sources/DiskImage.h"
#include "Sources/ShareFolder.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestImageFixture.h"
#include "Support/TestPng.h"
#include "Support/TestShareTree.h"
#include "Support/TestTreeSources.h"
#include "StringUtil.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::vector<std::byte> ReadAll(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    std::vector<char> chars((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i)
        bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

void WriteBytes(const std::filesystem::path& file, const std::vector<std::byte>& bytes)
{
    std::ofstream stream(file, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

BrowserPreviewResult RunPreview(const std::shared_ptr<const FileSource>& source, const std::string& name, PreviewKind kind)
{
    const auto entry = source->Stat("/" + name);
    REQUIRE(entry.has_value());
    BrowserPreviewTask task(source, "/" + name, entry->size, kind, 7);
    task.Run();
    CHECK(task.Serial() == 7);
    return task.Result();
}

GptPartition Partition(std::uint64_t sectors, std::uint32_t slot)
{
    GptPartition partition;
    partition.slot = slot;
    partition.startLba = 100 + slot * 1000000ull;
    partition.endLba = partition.startLba + sectors - 1;
    return partition;
}

} // namespace

TEST_CASE("PreviewClassifier decides by the last extension, any case")
{
    CHECK(PreviewClassifier::Classify("Game.PNG") == PreviewKind::Image);
    CHECK(PreviewClassifier::Classify("a.b.jpeg") == PreviewKind::Image);
    CHECK(PreviewClassifier::Classify("x.bmp") == PreviewKind::Image);
    CHECK(PreviewClassifier::Classify("gamelist.xml") == PreviewKind::Text);
    CHECK(PreviewClassifier::Classify("batocera.CONF") == PreviewKind::Text);
    CHECK(PreviewClassifier::Classify("notes.txt") == PreviewKind::Text);
    CHECK(PreviewClassifier::Classify("Game.sfc") == PreviewKind::Other);
    CHECK(PreviewClassifier::Classify("noextension") == PreviewKind::Other);
    CHECK(PreviewClassifier::Classify("trailingdot.") == PreviewKind::Other);
    CHECK(PreviewClassifier::Classify("movie.mp4") == PreviewKind::Other);
}

TEST_CASE("PartitionBarLayout gives widths in proportion, never under the minimum, filling the bar")
{
    // One large and one tiny partition: the tiny one gets the minimum, the large one the rest.
    const std::vector<GptPartition> two = {Partition(100000, 0), Partition(10000000, 1)};
    const std::vector<PartitionSegment> segments = PartitionBarLayout::Compute(two, 500.0f, 64.0f, 3.0f);
    REQUIRE(segments.size() == 2);
    CHECK(segments[0].width == doctest::Approx(64.0f));
    CHECK(segments[0].x == doctest::Approx(0.0f));
    CHECK(segments[1].x == doctest::Approx(67.0f));
    CHECK(segments[1].width == doctest::Approx(500.0f - 3.0f - 64.0f));

    // Comparable sizes: plain proportions.
    const std::vector<GptPartition> halves = {Partition(1000000, 0), Partition(3000000, 1)};
    const std::vector<PartitionSegment> parts = PartitionBarLayout::Compute(halves, 403.0f, 10.0f, 3.0f);
    CHECK(parts[0].width == doctest::Approx(100.0f));
    CHECK(parts[1].width == doctest::Approx(300.0f));

    // Many tiny partitions on a narrow bar: the minimums win and the bar overflows rather than shrinking them.
    std::vector<GptPartition> many;
    for (std::uint32_t i = 0; i < 10; ++i)
        many.push_back(Partition(100, i));
    for (const PartitionSegment& segment : PartitionBarLayout::Compute(many, 100.0f, 20.0f, 2.0f))
        CHECK(segment.width >= 20.0f - 0.001f);

    CHECK(PartitionBarLayout::Compute({}, 500.0f, 64.0f, 3.0f).empty());
    CHECK(PartitionBarLayout::Compute(two, 0.0f, 64.0f, 3.0f).empty());
}

TEST_CASE("BrowserEntryOrder puts folders first and sorts names without regard to case")
{
    std::vector<FileEntry> entries(5);
    entries[0].name = "zebra.txt";
    entries[0].kind = FileKind::File;
    entries[1].name = "Beta";
    entries[1].kind = FileKind::Directory;
    entries[2].name = "apple.txt";
    entries[2].kind = FileKind::File;
    entries[3].name = "alpha";
    entries[3].kind = FileKind::Directory;
    entries[4].name = "Apple.txt";
    entries[4].kind = FileKind::File;
    BrowserEntryOrder::Sort(entries);
    CHECK(entries[0].name == "alpha");
    CHECK(entries[1].name == "Beta");
    CHECK(entries[2].name == "Apple.txt");
    CHECK(entries[3].name == "apple.txt");
    CHECK(entries[4].name == "zebra.txt");
}

TEST_CASE("BrowserFormat writes sizes, dates and details")
{
    CHECK(BrowserFormat::Size(0) == "0 B");
    CHECK(BrowserFormat::Size(1023) == "1023 B");
    CHECK(BrowserFormat::Size(1536) == "1.5 KB");
    CHECK(BrowserFormat::Size(3ull * 1024 * 1024) == "3.0 MB");
    CHECK(BrowserFormat::Size(5ull * 1024 * 1024 * 1024) == "5.0 GB");
    CHECK(BrowserFormat::Time(0).empty());
    CHECK(BrowserFormat::Time(86400) == "1970-01-02 00:00");
    FileEntry link;
    link.name = "x";
    link.kind = FileKind::Missing;
    link.isSymlink = true;
    link.linkTarget = "../nowhere";
    link.linkState = LinkState::Broken;
    const std::string details = BrowserFormat::EntryDetails(link, "/links/x");
    CHECK(details.find("Link to: ../nowhere") != std::string::npos);
    CHECK(details.find("broken") != std::string::npos);
}

TEST_CASE("ExportNames refuses names that mean something else in a path")
{
    CHECK(ExportNames::IsSafe("Example Quest.sfc"));
    CHECK(ExportNames::IsSafe("Caf\xC3\xA9 (USA) [!].zip"));
    CHECK_FALSE(ExportNames::IsSafe(""));
    CHECK_FALSE(ExportNames::IsSafe("."));
    CHECK_FALSE(ExportNames::IsSafe(".."));
    CHECK_FALSE(ExportNames::IsSafe("a\\b"));
    CHECK_FALSE(ExportNames::IsSafe("C:evil"));
    CHECK_FALSE(ExportNames::IsSafe("a/b"));
    CHECK_FALSE(ExportNames::IsSafe("what?"));
    CHECK_FALSE(ExportNames::IsSafe("tab\tname"));
    CHECK_FALSE(ExportNames::IsSafe("trailing "));
    CHECK_FALSE(ExportNames::IsSafe("trailing."));
}

TEST_CASE("ExportDestination refuses a place inside a folder source, existing or not")
{
    TestFolder folder("ExportDestination");
    const std::filesystem::path root = folder.Path() / "source";
    std::filesystem::create_directories(root / "roms");
    std::filesystem::create_directories(folder.Path() / "elsewhere");
    const std::vector<std::pair<std::string, std::filesystem::path>> roots = {{"My Share", root}};
    CHECK(ExportDestination::Refusal(folder.Path() / "elsewhere" / "file.bin", roots).empty());
    CHECK(ExportDestination::Refusal(folder.Path(), roots).empty());
    CHECK(ExportDestination::Refusal(root, roots).find("My Share") != std::string::npos);
    CHECK(ExportDestination::Refusal(root / "roms" / "file.bin", roots).find("inside the folder source") != std::string::npos);
    CHECK_FALSE(ExportDestination::Refusal(root / "not" / "there" / "yet.bin", roots).empty());
    // Written with a detour through "..".
    CHECK_FALSE(ExportDestination::Refusal(folder.Path() / "elsewhere" / ".." / "source" / "x", roots).empty());
    // A sibling folder with the same beginning is not inside.
    std::filesystem::create_directories(folder.Path() / "source2");
    CHECK(ExportDestination::Refusal(folder.Path() / "source2" / "x", roots).empty());
    // A source that does not exist is no restriction.
    CHECK(ExportDestination::Refusal(folder.Path() / "x", {{"Gone", folder.Path() / "gone"}}).empty());
}

TEST_CASE("FileExporter copies a file from an image and from a folder, byte for byte, through a temporary name")
{
    TestShareTree tree = TestShareTree::Stress(1024);
    TestTreeSources sources("FileExporterSources", tree);
    TestFolder out("FileExporterOut");
    for (const bool image : {false, true})
    {
        const std::shared_ptr<FileSource> source = image ? sources.OpenImage() : sources.OpenFolder();
        for (const char* path : {"/roms/big/Large File.bin", "/roms/fragmented/Scattered.bin", "/roms/blocks/Empty.bin", "/roms/blocks/OneOver.bin"})
        {
            BrowserTaskState state;
            const std::filesystem::path target = out.Path() / (std::string(image ? "i" : "f") + std::to_string(std::hash<std::string>{}(path)) + ".bin");
            const ExportResult result = FileExporter::ExportFile(*source, path, target, &state);
            INFO(path << " " << result.error);
            REQUIRE(result.Succeeded());
            CHECK(ReadAll(target) == tree.Find(path)->bytes);
            CHECK(state.bytesDone == tree.Find(path)->bytes.size());
            CHECK(state.filesDone == 1);
            CHECK_FALSE(std::filesystem::exists(target.string() + FileExporter::TemporarySuffix));
        }
        // A folder, and a path that is not there.
        CHECK(FileExporter::ExportFile(*source, "/roms/big", out.Path() / "x.bin", nullptr).failed);
        CHECK(FileExporter::ExportFile(*source, "/roms/nothing.bin", out.Path() / "y.bin", nullptr).failed);
        CHECK_FALSE(std::filesystem::exists(out.Path() / "x.bin"));
        CHECK_FALSE(std::filesystem::exists(out.Path() / "y.bin"));
    }
}

TEST_CASE("A cancelled FileExporter leaves nothing under the real name or the temporary one")
{
    TestShareTree tree = TestShareTree::Stress(1024);
    TestTreeSources sources("FileExporterCancel", tree, false);
    const std::shared_ptr<FileSource> source = sources.OpenFolder();
    TestFolder out("FileExporterCancelOut");
    // An older file of the same name stays as it was.
    const std::filesystem::path target = out.Path() / "Large.bin";
    {
        std::ofstream old(target, std::ios::binary);
        old << "old content";
    }
    BrowserTaskState state;
    state.cancel = true;
    const ExportResult result = FileExporter::ExportFile(*source, "/roms/big/Large File.bin", target, &state);
    CHECK(result.cancelled);
    CHECK_FALSE(result.failed);
    CHECK(ReadAll(target).size() == 11);
    CHECK_FALSE(std::filesystem::exists(target.string() + FileExporter::TemporarySuffix));
}

TEST_CASE("DirectoryExporter copies recursively, skips links to folders and bad names, and counts")
{
    TestShareTree tree = TestShareTree::Games();
    tree.AddFile("/export/sub/deeper/File.bin", TestBytes::Pattern(3000, 21));
    tree.AddFile("/export/Top.txt", TestBytes::FromText("top"));
    tree.AddFile("/export/bad\\name.txt", TestBytes::FromText("a name with a backslash"));
    tree.AddFile("/export/empty.bin", {});
    tree.AddDirectory("/export/emptyfolder");
    tree.AddSymlink("/export/linkfile", "Top.txt");
    tree.AddSymlink("/export/linkfolder", "sub");
    tree.AddSymlink("/export/linkbroken", "nothing.bin");
    tree.AddSymlink("/export/loopA", "loopB");
    tree.AddSymlink("/export/loopB", "loopA");
    TestImageFixture image("DirectoryExporterImage", 1024, tree);
    auto opened = DiskImage::Open(image.ImagePath());
    REQUIRE(opened.has_value());
    TestFolder out("DirectoryExporterOut");

    BrowserTaskState state;
    const ExportResult result = DirectoryExporter::ExportDirectory(**opened, "/export", out.Path(), "export", &state);
    REQUIRE_MESSAGE(!result.failed, result.error);
    CHECK(result.failures.empty());
    const std::filesystem::path root = out.Path() / "export";
    CHECK(ReadAll(root / "sub" / "deeper" / "File.bin") == tree.Find("/export/sub/deeper/File.bin")->bytes);
    CHECK(ReadAll(root / "Top.txt") == tree.Find("/export/Top.txt")->bytes);
    CHECK(ReadAll(root / "linkfile") == tree.Find("/export/Top.txt")->bytes);
    CHECK(std::filesystem::exists(root / "empty.bin"));
    CHECK(std::filesystem::is_directory(root / "emptyfolder"));
    CHECK_FALSE(std::filesystem::exists(root / "linkfolder"));
    CHECK_FALSE(std::filesystem::exists(root / "linkbroken"));
    CHECK_FALSE(std::filesystem::exists(root / "loopA"));
    CHECK(result.filesWritten == 4);
    CHECK(result.bytesWritten == 3006);
    CHECK(state.filesTotal.load() == 4);
    CHECK(state.bytesDone.load() == state.bytesTotal.load());
    // Listed: the folder link, the broken link, both loop links and the name with a backslash.
    CHECK(result.skipped.size() == 5);
    std::size_t badName = 0;
    for (const std::string& line : result.skipped)
        badName += line.find("cannot be used as a file name") != std::string::npos ? 1 : 0;
    CHECK(badName == 1);
    // Nothing was written outside the destination.
    CHECK_FALSE(std::filesystem::exists(out.Path() / "bad"));
    CHECK(result.SummaryText().find("skipped") != std::string::npos);

    // A path that is a file, and the root of the share.
    CHECK(DirectoryExporter::ExportDirectory(**opened, "/export/Top.txt", out.Path(), "x", nullptr).failed);
    CHECK(DirectoryExporter::ExportDirectory(**opened, "/export", out.Path(), "a\\b", nullptr).failed);
}

TEST_CASE("A cancelled DirectoryExporter stops and reports it")
{
    TestShareTree tree = TestShareTree::Games();
    TestTreeSources sources("DirectoryExporterCancel", tree, false);
    const std::shared_ptr<FileSource> source = sources.OpenFolder();
    TestFolder out("DirectoryExporterCancelOut");
    BrowserTaskState state;
    state.cancel = true;
    const ExportResult result = DirectoryExporter::ExportDirectory(*source, "/roms", out.Path(), "roms", &state);
    CHECK(result.cancelled);
    CHECK(result.filesWritten == 0);
}

TEST_CASE("BrowserSearch finds names anywhere in the tree, ASCII case ignored, and limits the list")
{
    TestShareTree tree = TestShareTree::Games();
    tree.Append(TestShareTree::Stress(1024));
    TestTreeSources sources("BrowserSearch", tree, false);
    const std::shared_ptr<FileSource> source = sources.OpenFolder();
    auto built = MemFileTree::Build(*source, "/", -1, nullptr);
    REQUIRE(built.has_value());

    BrowserSearchResult bottom = BrowserSearch::Find(*built, "BOTTOM");
    REQUIRE(bottom.hits.size() == 1);
    CHECK(bottom.hits[0].path == "/deep/Level a/Level b/Level c/Level d/Level e/Level f/Level g/Level h/Level i/Level j/Level k/Level l/Level m/Bottom.txt");
    CHECK(bottom.hits[0].entry.kind == FileKind::File);
    // A folder matches by its name too; the order is that of the tree.
    BrowserSearchResult level = BrowserSearch::Find(*built, "level m");
    REQUIRE(level.hits.size() == 1);
    CHECK(level.hits[0].entry.kind == FileKind::Directory);
    BrowserSearchResult entries = BrowserSearch::Find(*built, "entry 00");
    CHECK(entries.totalMatches == 100);
    CHECK(BrowserSearch::Find(*built, "entry 00", 10).hits.size() == 10);
    CHECK(BrowserSearch::Find(*built, "entry 00", 10).totalMatches == 100);
    CHECK(BrowserSearch::Find(*built, "").hits.empty());
    CHECK(BrowserSearch::Find(*built, "no such name").totalMatches == 0);
    // Accents are matched as they are (the search is ASCII case insensitive only).
    CHECK(BrowserSearch::Find(*built, "D\xC3\xA9j\xC3\xA0").totalMatches == 1);
}

TEST_CASE("BrowserPreviewTask decodes a picture with limits, reads the start of a text file and refuses what is not text")
{
    TestFolder folder("BrowserPreview");
    const std::filesystem::path share = folder.Path() / "share";
    std::filesystem::create_directories(share);
    WriteBytes(share / "tiny.png", TestPng::Build(16, 8));
    WriteBytes(share / "wide.png", TestPng::Build(2000, 20));
    WriteBytes(share / "broken.png", TestBytes::Pattern(100, 3));
    WriteBytes(share / "short.txt", TestBytes::FromText("line one\nline two\n"));
    WriteBytes(share / "long.txt", std::vector<std::byte>(10000, std::byte{'a'}));
    WriteBytes(share / "binary.txt", TestBytes::Pattern(500, 9));
    std::string accents = "caf\xC3\xA9 ";
    accents.resize(4095, 'x');
    accents += "\xC3\xA9\xC3\xA9";
    WriteBytes(share / "cut.txt", TestBytes::FromText(accents));
    {
        // A file over the limit: sparse, never read.
        std::ofstream stream(share / "huge.png", std::ios::binary);
        stream.close();
        std::filesystem::resize_file(share / "huge.png", PreviewClassifier::MaxImageFileBytes + 1);
    }
    auto opened = ShareFolder::Open(share);
    REQUIRE(opened.has_value());
    const std::shared_ptr<const FileSource> source = std::move(*opened);

    BrowserPreviewResult tiny = RunPreview(source, "tiny.png", PreviewKind::Image);
    REQUIRE(tiny.image != nullptr);
    CHECK(tiny.error.empty());
    CHECK(tiny.image->width == 16);
    CHECK(tiny.image->height == 8);
    // A wide picture is reduced to fit, its own size is reported.
    BrowserPreviewResult wide = RunPreview(source, "wide.png", PreviewKind::Image);
    REQUIRE(wide.image != nullptr);
    CHECK(wide.imageWidth == 2000);
    CHECK(wide.image->width == PreviewClassifier::MaxPreviewSide);
    CHECK(RunPreview(source, "broken.png", PreviewKind::Image).error.size() > 0);
    CHECK(RunPreview(source, "broken.png", PreviewKind::Image).image == nullptr);
    BrowserPreviewResult huge = RunPreview(source, "huge.png", PreviewKind::Image);
    CHECK(huge.image == nullptr);
    CHECK(huge.error.find("too large") != std::string::npos);

    BrowserPreviewResult shortText = RunPreview(source, "short.txt", PreviewKind::Text);
    CHECK(shortText.text == "line one\nline two\n");
    CHECK_FALSE(shortText.truncated);
    BrowserPreviewResult longText = RunPreview(source, "long.txt", PreviewKind::Text);
    CHECK(longText.text.size() == PreviewClassifier::MaxTextBytes);
    CHECK(longText.truncated);
    CHECK(RunPreview(source, "binary.txt", PreviewKind::Text).binary);
    // A cut in the middle of a character is cleaned, never shown broken.
    BrowserPreviewResult cut = RunPreview(source, "cut.txt", PreviewKind::Text);
    CHECK(GenericData::StringUtil::IsValidUtf8(cut.text));
    CHECK(cut.truncated);
}
