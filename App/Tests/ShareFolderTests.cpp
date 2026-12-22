// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Sources/DiskImage.h"
#include "Sources/MemoryByteSink.h"
#include "Sources/ShareFolder.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestImageFixture.h"
#include "Support/TestSourceChecks.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::unique_ptr<ShareFolder> OpenFolder(const std::filesystem::path& root)
{
    auto folder = ShareFolder::Open(root);
    REQUIRE_MESSAGE(folder.has_value(), folder.error().ToString());
    return std::move(*folder);
}

} // namespace

TEST_CASE("ShareFolder with the layout <root>/roms/<system>")
{
    TestFolder folder("ShareFolderRoms");
    const TestShareTree tree = TestShareTree::Games();
    tree.WriteToFolder(folder.Path());
    const auto share = OpenFolder(folder.Path());
    CHECK(share->HasRomsFolder());
    CHECK(share->SystemDirectory("snes") == "/roms/snes");
    CHECK(share->ResolveSharePath("snes", "./images/Example Quest-image.png") == "/roms/snes/images/Example Quest-image.png");
    CHECK(share->Describe().find("folder") == 0);
    TestSourceChecks::CheckMatchesTree(*share, tree);

    const auto listing = share->ListDirectory("/roms/snes");
    REQUIRE(listing.has_value());
    REQUIRE(listing->size() == 4);
    CHECK((*listing)[0].name == "Caf\xC3\xA9 D\xC3\xA9j\xC3\xA0 Vu \xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0.sfc");
    CHECK((*listing)[3].kind == FileKind::Directory);
    CHECK((*listing)[1].modifiedTime > 1000000000);
    // An empty system folder is listed as a directory with no entries.
    CHECK(share->ListDirectory("/roms/gba")->empty());
}

TEST_CASE("ShareFolder with the layout <root>/<system>")
{
    TestFolder folder("ShareFolderFlat");
    const TestShareTree tree = TestShareTree::Games();
    tree.WriteToFolder(folder.Path(), "/roms");
    const auto share = OpenFolder(folder.Path());
    CHECK_FALSE(share->HasRomsFolder());
    CHECK(share->SystemDirectory("snes") == "/snes");
    CHECK(share->ResolveSharePath("snes", "./images/Example Quest-image.png") == "/snes/images/Example Quest-image.png");
    TestSourceChecks::CheckMatchesTree(*share, tree, "/roms");
    CHECK(share->IsFile("/nes/Sample Game.nes"));
    CHECK(share->FileSize("/nes/Sample Game.nes") == 5000);
}

TEST_CASE("ShareFolder answers for missing paths and refuses invalid ones")
{
    TestFolder folder("ShareFolderPaths");
    TestShareTree::Games().WriteToFolder(folder.Path());
    const auto share = OpenFolder(folder.Path());

    CHECK_FALSE(share->Exists("/roms/nothing"));
    CHECK(share->Stat("/roms/nothing")->kind == FileKind::Missing);
    CHECK(share->FileSize("/roms/snes") == -1);
    CHECK_FALSE(share->ListDirectory("/roms/nothing").has_value());
    CHECK_FALSE(share->ListDirectory("/roms/nes/Sample Game.nes").has_value());
    CHECK_FALSE(share->OpenFile("/roms/snes").has_value());
    CHECK_FALSE(share->OpenFile("/roms/nothing").has_value());

    // ".." cannot leave the root, and parts that are not plain names are invalid.
    CHECK(share->IsFile("/../../roms/nes/Sample Game.nes"));
    CHECK_FALSE(share->Stat("/roms\\nes").has_value());
    CHECK_FALSE(share->Stat("/C:/Windows").has_value());
    CHECK_FALSE(share->ReadFile("/roms/..\\..\\x").has_value());

    // Not a folder.
    CHECK_FALSE(ShareFolder::Open(folder.Path() / "roms" / "empty.txt").has_value());
    CHECK_FALSE(ShareFolder::Open(folder.Path() / "missing").has_value());
}

TEST_CASE("ShareFolder streams and limits reads like every FileSource")
{
    TestFolder folder("ShareFolderStream");
    TestShareTree tree;
    tree.AddFile("/roms/big/Large File.bin", TestBytes::Pattern(1500000, 11));
    tree.WriteToFolder(folder.Path());
    const auto share = OpenFolder(folder.Path());
    MemoryByteSink sink;
    REQUIRE(share->CopyFileTo("/roms/big/Large File.bin", sink, 65536).has_value());
    CHECK(sink.Bytes() == tree.Entries()[0].bytes);
    CHECK_FALSE(share->ReadFile("/roms/big/Large File.bin", 1000).has_value());
    const auto source = share->OpenFile("/roms/big/Large File.bin");
    REQUIRE(source.has_value());
    std::vector<std::byte> buffer(50);
    CHECK((*source)->Read(1499975, buffer).value() == 25);
    CHECK((*source)->Read(1500000, buffer).value() == 0);
}

TEST_CASE("an image and a folder holding the same tree give the same answers")
{
    for (const std::uint32_t blockSize : {1024u, 4096u})
    {
        INFO("block size " << blockSize);
        TestImageFixture fixture("SourceParity", blockSize);
        // The same tree without the links (a folder cannot hold them in a test).
        TestShareTree plain = TestShareTree::Games();
        const TestShareTree stress = TestShareTree::Stress(blockSize);
        for (const TestShareEntry& entry : stress.Entries())
        {
            // The 600-entry folder is covered by its own test; here it would only make the folder source slow to build.
            if (!entry.path.starts_with("/many/"))
                plain.AddFile(entry.path, entry.bytes);
        }

        TestFolder folder("SourceParityFolder");
        plain.WriteToFolder(folder.Path());
        const auto share = OpenFolder(folder.Path());
        const auto image = DiskImage::Open(fixture.ImagePath());
        REQUIRE(image.has_value());

        TestSourceChecks::CheckMatchesTree(*share, plain);
        TestSourceChecks::CheckMatchesTree(**image, plain);

        // The directories of the tree list exactly the same names, kinds and sizes in both.
        std::vector<std::string> directories = {"/roms", "/roms/snes", "/roms/nes", "/roms/gba", "/roms/fragmented", "/roms/blocks", "/deep"};
        for (const std::string& directory : directories)
        {
            const auto fromFolder = share->ListDirectory(directory);
            const auto fromImage = (*image)->ListDirectory(directory);
            REQUIRE(fromFolder.has_value());
            REQUIRE(fromImage.has_value());
            std::vector<std::string> folderNames;
            std::vector<std::string> imageNames;
            for (const FileEntry& entry : *fromFolder)
                folderNames.push_back(entry.name + (entry.kind == FileKind::Directory ? "/" : ":" + std::to_string(entry.size)));
            for (const FileEntry& entry : *fromImage)
            {
                // The image also holds the links and "many" and the like at some levels: compare the names the folder has.
                imageNames.push_back(entry.name + (entry.kind == FileKind::Directory ? "/" : ":" + std::to_string(entry.size)));
            }
            for (const std::string& name : folderNames)
                CHECK_MESSAGE(std::ranges::find(imageNames, name) != imageNames.end(), directory << " " << name);
            CHECK_MESSAGE(folderNames.size() == imageNames.size(), directory);
        }
    }
}
