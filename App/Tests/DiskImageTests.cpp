// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "Sources/DiskImage.h"
#include "Sources/MemFileTree.h"
#include "Sources/MemoryByteSink.h"
#include "Support/TestBytes.h"
#include "Support/TestImageFixture.h"
#include "Support/TestSourceChecks.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::unique_ptr<DiskImage> OpenImage(const TestImageFixture& fixture)
{
    auto image = DiskImage::Open(fixture.ImagePath());
    REQUIRE_MESSAGE(image.has_value(), image.error().ToString());
    return std::move(*image);
}

// One thread of the concurrency test: lists, reads and compares everything under /roms, and follows a link.
void ReadEverything(const DiskImage& image, const TestShareTree& tree, std::atomic<int>& failures, int thread)
{
    for (int round = 0; round < 3; ++round)
    {
        for (const TestShareEntry& entry : tree.Entries())
        {
            if (entry.isSymlink || entry.isDirectory || !entry.path.starts_with("/roms/"))
                continue;
            // Each thread starts at another file so that they do not all read the same one at once.
            if ((std::hash<std::string>{}(entry.path) + static_cast<std::size_t>(thread) + static_cast<std::size_t>(round)) % 3 != 0)
                continue;
            const auto bytes = image.ReadFile(entry.path);
            if (!bytes || *bytes != entry.bytes)
                ++failures;
        }
        const auto listing = image.ListDirectory("/roms/snes");
        if (!listing || listing->size() != 4)
            ++failures;
        const auto linked = image.ReadFile("/links/block");
        if (!linked || linked->empty())
            ++failures;
    }
}

} // namespace

TEST_CASE("DiskImage opens a test image and describes it")
{
    TestImageFixture fixture("DiskImageOpen", 4096);
    const auto image = OpenImage(fixture);
    CHECK(image->ImagePath() == fixture.ImagePath());
    CHECK(image->ImageSize() == fixture.Disk().bytes.size());
    CHECK(image->Describe().find("Test.img") != std::string::npos);
    CHECK(image->Gpt().Partitions().size() == 2);
    CHECK(image->SharePartition().name == "SHARE");
    CHECK(image->SystemDirectory("snes") == "/roms/snes");
    CHECK(image->ResolveSharePath("snes", "./images/Example Quest-image.png") == "/roms/snes/images/Example Quest-image.png");
    CHECK(image->ResolveSharePath("snes", "../nes/x.nes") == "/roms/nes/x.nes");
}

TEST_CASE("DiskImage gives access to the BOOT partition bytes without parsing FAT32")
{
    TestImageFixture fixture("DiskImageBoot", 4096);
    const auto image = OpenImage(fixture);
    const GptPartition* boot = image->Gpt().BootPartition();
    REQUIRE(boot != nullptr);
    const auto region = image->PartitionRegion(*boot);
    REQUIRE(region.has_value());
    CHECK(region->Length() == fixture.Disk().bootLength);
    const auto sector = region->Read(0, 512, "boot sector");
    REQUIRE(sector.has_value());
    CHECK((*sector)[510] == std::byte{0x55});
    CHECK((*sector)[511] == std::byte{0xAA});
    CHECK(TestBytes::ToText(std::span<const std::byte>(sector->data() + 71, 11)) == "BOOT       ");
    // Not beyond the partition.
    CHECK_FALSE(region->Read(region->Length() - 10, 20, "past the end").has_value());
}

TEST_CASE("DiskImage reports what is wrong when an image cannot be opened")
{
    TestImageFixture fixture("DiskImageErrors", 4096);
    const auto missing = DiskImage::Open(fixture.FolderPath() / "Missing.img");
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().Message().find("Missing.img") != std::string_view::npos);

    // Not a GPT.
    const auto notGpt = DiskImage::Open(fixture.WriteVariant("NotGpt.img", std::vector<std::byte>(100000)));
    REQUIRE_FALSE(notGpt.has_value());
    CHECK(notGpt.error().Message().find("not a GPT disk image") != std::string_view::npos);

    // A GPT without a Linux partition.
    std::vector<TestPartition> partitions(1);
    partitions[0].typeGuidBytes = TestDiskImage::BasicDataTypeBytes();
    partitions[0].bytes = TestDiskImage::MakeBootPartition();
    const auto noShare = DiskImage::Open(fixture.WriteVariant("NoShare.img", TestDiskImage::BuildGpt(partitions).bytes));
    REQUIRE_FALSE(noShare.has_value());
    CHECK(noShare.error().Message().find("no Linux file system") != std::string_view::npos);

    // A Linux partition that is not ext4.
    partitions.resize(2);
    partitions[1].typeGuidBytes = TestDiskImage::LinuxTypeBytes();
    partitions[1].bytes = TestBytes::Pattern(64 * 1024, 1);
    const auto notExt4 = DiskImage::Open(fixture.WriteVariant("NotExt4.img", TestDiskImage::BuildGpt(partitions).bytes));
    REQUIRE_FALSE(notExt4.has_value());
    CHECK(notExt4.error().Message().find("magic") != std::string_view::npos);
    CHECK(notExt4.error().Message().find("SHARE partition") != std::string_view::npos);
}

TEST_CASE("the same questions give the same answers through the FileSource interface")
{
    TestImageFixture fixture("DiskImageSource", 4096);
    const auto image = OpenImage(fixture);
    const FileSource& source = *image;
    CHECK(source.Exists("/roms/snes"));
    CHECK(source.IsDirectory("/roms/snes"));
    CHECK_FALSE(source.IsFile("/roms/snes"));
    CHECK(source.IsFile("/roms/snes/gamelist.xml"));
    CHECK(source.FileSize("/roms/nes/Sample Game.nes") == 5000);
    CHECK(source.FileSize("/roms/snes") == -1);
    CHECK(source.FileSize("/roms/missing") == -1);
    CHECK_FALSE(source.Exists("/roms/missing"));
    const auto missing = source.Stat("/roms/missing/deeper");
    REQUIRE(missing.has_value());
    CHECK(missing->kind == FileKind::Missing);
}

TEST_CASE("FindFileByBaseName relinks a ROM to another container format in an image")
{
    TestFolder folder("DiskImageBaseName");
    TestShareTree tree;
    tree.AddFile("/roms/psx/Game (USA).chd", TestBytes::Pattern(100, 1));
    tree.AddFile("/roms/psx/Game (USA).png", TestBytes::Pattern(100, 2));
    tree.AddFile("/roms/psx/Game (USA).txt", TestBytes::Pattern(100, 3));
    tree.AddFile("/roms/psx/Other Game.bin", TestBytes::Pattern(100, 4));
    TestExt4Writer writer{TestExt4Options{}};
    tree.WriteTo(writer);
    const std::filesystem::path path = folder.Path() / "Small.img";
    TestDiskImage::WriteFile(path, TestDiskImage::BuildBatoceraLike(writer.Build()).bytes);
    const auto image = DiskImage::Open(path);
    REQUIRE(image.has_value());
    // The recorded name has an older format: the .chd beside it is found; pictures and text are never answers.
    CHECK((*image)->FindFileByBaseName("psx", "./Game (USA).pbp") == "/roms/psx/Game (USA).chd");
    CHECK((*image)->FindFileByBaseName("psx", "./game (usa).cue") == "/roms/psx/Game (USA).chd");
    // The file asked for itself is not an answer.
    CHECK((*image)->FindFileByBaseName("psx", "./Game (USA).chd").empty());
    CHECK((*image)->FindFileByBaseName("psx", "./Other Game.bin").empty());
    CHECK((*image)->FindFileByBaseName("psx", "./Nothing.bin").empty());
    CHECK((*image)->FindFileByBaseName("missing", "./x.bin").empty());
}

TEST_CASE("MemFileTree is a snapshot of a source")
{
    TestImageFixture fixture("DiskImageTree", 4096);
    const auto image = OpenImage(fixture);
    const auto tree = MemFileTree::Build(*image, "/roms");
    REQUIRE(tree.has_value());
    CHECK(tree->RootPath() == "/roms");
    CHECK(tree->IsDirectory("/roms/snes"));
    CHECK(tree->IsFile("/roms/snes/Example Quest.sfc"));
    CHECK(tree->FileSize("/roms/nes/Sample Game.nes") == 5000);
    CHECK(tree->FileSize("/roms/nes") == -1);
    CHECK_FALSE(tree->Exists("/roms/nothing"));
    CHECK_FALSE(tree->Exists("/links/fast")); // outside the root
    CHECK(tree->Children("/roms/snes").size() == 4);
    CHECK(tree->Children("/roms/many").empty());
    CHECK(tree->Children("/many").empty());
    CHECK(tree->Find("/roms/deep") == nullptr);
    // 600 + the games and shapes below /roms.
    std::size_t files = 0;
    std::uint64_t bytes = 0;
    for (const TestShareEntry& entry : fixture.Tree().Entries())
    {
        if (!entry.isDirectory && !entry.isSymlink && entry.path.starts_with("/roms/"))
        {
            ++files;
            bytes += entry.bytes.size();
        }
    }
    CHECK(tree->TotalFileBytes() == bytes);
    CHECK(tree->NodeCount() > files);

    // A depth limit leaves the deeper directories unread, marked as such.
    const auto shallow = MemFileTree::Build(*image, "/roms", 0);
    REQUIRE(shallow.has_value());
    const MemFileNode* snes = shallow->Find("/roms/snes");
    REQUIRE(snes != nullptr);
    CHECK_FALSE(snes->childrenLoaded);
    CHECK(snes->children.empty());

    // Links to directories are listed but not entered.
    const auto links = MemFileTree::Build(*image, "/");
    REQUIRE(links.has_value());
    const MemFileNode* directoryLink = links->Find("/links/directory");
    REQUIRE(directoryLink != nullptr);
    CHECK(directoryLink->entry.isSymlink);
    CHECK_FALSE(directoryLink->childrenLoaded);
    CHECK(links->IsFile("/roms/snes/Example Quest.sfc"));

    // A cancelled walk is an Error.
    struct AlwaysCancelled : CancelCheck
    {
        bool IsCancelled() const override { return true; }
    };
    AlwaysCancelled cancel;
    const auto cancelled = MemFileTree::Build(*image, "/", -1, &cancel);
    REQUIRE_FALSE(cancelled.has_value());
    CHECK(cancelled.error().Message().find("cancelled") != std::string_view::npos);
    CHECK_FALSE(MemFileTree::Build(*image, "/roms/nothing").has_value());
}

TEST_CASE("one DiskImage can be read from several threads at once")
{
    TestImageFixture fixture("DiskImageThreads", 1024);
    const auto image = OpenImage(fixture);
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t)
        threads.emplace_back(&ReadEverything, std::cref(*image), std::cref(fixture.Tree()), std::ref(failures), t);
    for (std::thread& thread : threads)
        thread.join();
    CHECK(failures.load() == 0);

    // Opening the same file again gives an independent object (own file handle) with the same answers.
    const auto second = OpenImage(fixture);
    CHECK(second->ListDirectory("/roms/snes")->size() == 4);
}
