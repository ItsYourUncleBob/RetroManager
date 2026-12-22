// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <atomic>
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "Sources/DiskImage.h"
#include "Sources/Ext4FileSystem.h"
#include "Sources/Ext4Structs.h"
#include "Sources/MemoryByteSink.h"
#include "Support/TestBytes.h"
#include "Support/TestImageFixture.h"
#include "Support/TestSourceChecks.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

struct Layout
{
    std::uint32_t blockSize;
    bool is64Bit;
};

// 1 KB and 4 KB blocks, with 32-bit and 64-bit group descriptors.
constexpr std::array<Layout, 4> Layouts = {{{1024, false}, {4096, false}, {1024, true}, {4096, true}}};

std::unique_ptr<DiskImage> OpenImage(const TestImageFixture& fixture)
{
    auto image = DiskImage::Open(fixture.ImagePath());
    REQUIRE_MESSAGE(image.has_value(), image.error().ToString());
    return std::move(*image);
}

const std::vector<std::byte>& BytesOf(const TestImageFixture& fixture, const std::string& path)
{
    const TestShareEntry* entry = fixture.Tree().Find(path);
    REQUIRE_MESSAGE(entry != nullptr, path);
    return entry->bytes;
}

} // namespace

TEST_CASE("ext4 geometry is read for 1 KB and 4 KB blocks and both descriptor sizes")
{
    for (const Layout& layout : Layouts)
    {
        INFO("block size " << layout.blockSize << (layout.is64Bit ? ", 64-bit descriptors" : ", 32-bit descriptors"));
        TestImageFixture fixture("Ext4Geometry", layout.blockSize, layout.is64Bit);
        const auto image = OpenImage(fixture);
        const Ext4Geometry& geo = image->Share().Geometry();
        CHECK(geo.blockSize == layout.blockSize);
        CHECK(geo.blockCount == 6ull * 1024 * 1024 / layout.blockSize);
        CHECK(geo.blocksPerGroup == 1024 * 1024 / layout.blockSize);
        CHECK(geo.groupCount == 6);
        CHECK(geo.inodesPerGroup == 256);
        CHECK(geo.inodeCount == 6 * 256);
        CHECK(geo.inodeSize == 256);
        CHECK(geo.firstDataBlock == (layout.blockSize == 1024 ? 1u : 0u));
        CHECK(geo.is64Bit == layout.is64Bit);
        CHECK(geo.groupDescSize == (layout.is64Bit ? 64u : 32u));
        CHECK(geo.hasFileType);
        CHECK(geo.volumeName == "TESTSHARE");
        // The kernel documentation: the group descriptors follow the superblock's block: block 2 for 1 KB blocks (block 0 is the
        // boot block and block 1 the superblock), block 1 otherwise (the superblock is inside block 0).
        CHECK(geo.GroupDescriptorTableOffset() == (layout.blockSize == 1024 ? 2048u : 4096u));

        // Looked at in the raw image, independently of the reader: the magic of the superblock is at 1024 + 0x38, and in the
        // block the descriptors start in, the first group's inode table block is where the layout puts it.
        const std::span<const std::byte> raw(fixture.Disk().bytes);
        const std::uint64_t base = fixture.Disk().shareOffset;
        CHECK(TestBytes::Get16(raw, base + 1024 + 0x38) == 0xEF53);
        CHECK(TestBytes::Get32(raw, base + (layout.blockSize == 1024 ? 2048 : 4096) + 0x08) == (layout.blockSize == 1024 ? 5u : 4u));
        // With 1 KB blocks the block the old reader used for the table (block 1) holds the superblock.
        if (layout.blockSize == 1024)
            CHECK(TestBytes::Get16(raw, base + 1024 + 0x38) == 0xEF53);
    }
}

TEST_CASE("every file and folder of the tree is listed and reads back byte for byte")
{
    for (const Layout& layout : Layouts)
    {
        INFO("block size " << layout.blockSize << (layout.is64Bit ? ", 64-bit descriptors" : ", 32-bit descriptors"));
        TestImageFixture fixture("Ext4Content", layout.blockSize, layout.is64Bit);
        const auto image = OpenImage(fixture);
        TestSourceChecks::CheckMatchesTree(*image, fixture.Tree());
    }
}

TEST_CASE("a directory listing has names, kinds, sizes and times")
{
    TestImageFixture fixture("Ext4Listing", 4096);
    const auto image = OpenImage(fixture);
    const auto listing = image->ListDirectory("/roms/snes");
    REQUIRE(listing.has_value());
    REQUIRE(listing->size() == 4);
    CHECK((*listing)[0].name == "Caf\xC3\xA9 D\xC3\xA9j\xC3\xA0 Vu \xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0.sfc");
    CHECK((*listing)[0].size == 700);
    CHECK((*listing)[1].name == "Example Quest.sfc");
    CHECK((*listing)[1].kind == FileKind::File);
    CHECK((*listing)[1].size == BytesOf(fixture, "/roms/snes/Example Quest.sfc").size());
    CHECK((*listing)[2].name == "gamelist.xml");
    CHECK((*listing)[3].name == "images");
    CHECK((*listing)[3].kind == FileKind::Directory);
    CHECK((*listing)[3].size == 0);
    // The test writer gives every inode the modification time 1700000000 + its number.
    CHECK((*listing)[1].modifiedTime > 1700000000);
    CHECK_FALSE((*listing)[1].isSymlink);
    CHECK((*listing)[1].linkState == LinkState::None);

    // Not a directory, not there.
    CHECK_FALSE(image->ListDirectory("/roms/snes/gamelist.xml").has_value());
    CHECK_FALSE(image->ListDirectory("/roms/nothing").has_value());
}

TEST_CASE("files in several extents are mapped and read correctly")
{
    for (const Layout& layout : Layouts)
    {
        INFO("block size " << layout.blockSize);
        TestImageFixture fixture("Ext4Extents", layout.blockSize, layout.is64Bit);
        const auto image = OpenImage(fixture);
        const Ext4FileSystem& fs = image->Share();
        const std::uint32_t bs = layout.blockSize;

        // 40000 bytes, one block per extent with a gap between them.
        const auto scattered = fs.ResolvePath("/roms/fragmented/Scattered.bin");
        REQUIRE(scattered.has_value());
        const auto scatteredMap = fs.MapFile(scattered->inode);
        REQUIRE(scatteredMap.has_value());
        const std::size_t scatteredBlocks = (40000 + bs - 1) / bs;
        CHECK(scatteredMap->runs.size() == scatteredBlocks);
        for (std::size_t i = 1; i < scatteredMap->runs.size(); ++i)
        {
            CHECK(scatteredMap->runs[i].logicalBlock == i);
            CHECK(scatteredMap->runs[i].physicalBlock > scatteredMap->runs[i - 1].physicalBlock + 1); // never adjacent
        }
        // More than four extents: the inode holds an index node (depth 1) and the extents are in a block.
        const std::uint64_t inodeAt = fixture.Ext4().InodeOffset("/roms/fragmented/Scattered.bin");
        CHECK(TestBytes::Get16(fixture.Ext4().bytes, inodeAt + 0x28 + 6) == 1);
        const auto scatteredBytes = image->ReadFile("/roms/fragmented/Scattered.bin");
        REQUIRE(scatteredBytes.has_value());
        CHECK(*scatteredBytes == BytesOf(fixture, "/roms/fragmented/Scattered.bin"));

        // Three extents fit in the inode (depth 0).
        const auto three = fs.ResolvePath("/roms/fragmented/Three.bin");
        REQUIRE(three.has_value());
        CHECK(fs.MapFile(three->inode)->runs.size() == 3);
        CHECK(TestBytes::Get16(fixture.Ext4().bytes, fixture.Ext4().InodeOffset("/roms/fragmented/Three.bin") + 0x28 + 6) == 0);

        // A file larger than a block group (1 MB) is split where the next group's metadata is.
        const auto large = fs.ResolvePath("/roms/big/Large File.bin");
        REQUIRE(large.has_value());
        const auto largeMap = fs.MapFile(large->inode);
        REQUIRE(largeMap.has_value());
        CHECK(largeMap->runs.size() >= 2);
        std::uint64_t blocks = 0;
        for (const Ext4ExtentMap::Run& run : largeMap->runs)
            blocks += run.blockCount;
        CHECK(blocks == (1500000 + bs - 1) / bs);
        const std::uint64_t groupOfFirst = largeMap->runs.front().physicalBlock / fs.Geometry().blocksPerGroup;
        const std::uint64_t groupOfLast = largeMap->runs.back().physicalBlock / fs.Geometry().blocksPerGroup;
        CHECK(groupOfLast > groupOfFirst);
        const auto largeBytes = image->ReadFile("/roms/big/Large File.bin");
        REQUIRE(largeBytes.has_value());
        CHECK(*largeBytes == BytesOf(fixture, "/roms/big/Large File.bin"));
    }
}

TEST_CASE("an empty file, files of one block and one block plus a byte, a deep folder and a big folder")
{
    TestImageFixture fixture("Ext4Shapes", 1024);
    const auto image = OpenImage(fixture);

    const auto empty = image->Stat("/roms/blocks/Empty.bin");
    REQUIRE(empty.has_value());
    CHECK(empty->kind == FileKind::File);
    CHECK(empty->size == 0);
    const auto emptyBytes = image->ReadFile("/roms/blocks/Empty.bin");
    REQUIRE(emptyBytes.has_value());
    CHECK(emptyBytes->empty());
    MemoryByteSink sink;
    CHECK(image->CopyFileTo("/roms/blocks/Empty.bin", sink) == 0u);
    CHECK(sink.Bytes().empty());

    CHECK(image->FileSize("/roms/blocks/ExactBlock.bin") == 1024);
    CHECK(image->FileSize("/roms/blocks/OneOver.bin") == 1025);
    CHECK(*image->ReadFile("/roms/blocks/OneOver.bin") == BytesOf(fixture, "/roms/blocks/OneOver.bin"));

    const std::string deep = "/deep/Level a/Level b/Level c/Level d/Level e/Level f/Level g/Level h/Level i/Level j/Level k/Level l/Level m";
    CHECK(image->IsDirectory(deep));
    CHECK(image->IsFile(deep + "/Bottom.txt"));
    CHECK(TestBytes::ToText(*image->ReadFile(deep + "/Bottom.txt")) == "the bottom of a deep folder");

    // 600 entries: more than one directory block, listed completely and in order.
    const auto many = image->ListDirectory("/many");
    REQUIRE(many.has_value());
    REQUIRE(many->size() == 600);
    CHECK(many->front().name == "Entry 0000.txt");
    CHECK(many->back().name == "Entry 0599.txt");
    const auto directory = image->Share().ResolvePath("/many");
    REQUIRE(directory.has_value());
    CHECK(directory->inode.size / 1024 > 8);
}

TEST_CASE("symbolic links are followed inside the image and failures are reported")
{
    for (const std::uint32_t blockSize : {1024u, 4096u})
    {
        INFO("block size " << blockSize);
        TestImageFixture fixture("Ext4Links", blockSize);
        const auto image = OpenImage(fixture);
        const std::vector<std::byte>& quest = BytesOf(fixture, "/roms/snes/Example Quest.sfc");
        const std::vector<std::byte>& sample = BytesOf(fixture, "/roms/nes/Sample Game.nes");

        // A fast link (text in the inode), relative.
        const auto fast = image->Stat("/links/fast");
        REQUIRE(fast.has_value());
        CHECK(fast->kind == FileKind::File);
        CHECK(fast->size == quest.size());
        CHECK(fast->isSymlink);
        CHECK(fast->linkState == LinkState::Resolved);
        CHECK(fast->linkTarget == "../roms/snes/Example Quest.sfc");
        CHECK(*image->ReadFile("/links/fast") == quest);

        // Absolute, from the root of the file system, and absolute below the mount point of the system that wrote the image.
        CHECK(*image->ReadFile("/links/absolute") == sample);
        CHECK(*image->ReadFile("/links/mounted") == sample);
        CHECK(image->Stat("/links/mounted")->linkTarget == "/userdata/roms/nes/Sample Game.nes");

        // A link whose text does not fit in the inode (60 bytes or more) is stored in a block.
        const auto block = image->Stat("/links/block");
        REQUIRE(block.has_value());
        CHECK(block->linkTarget.size() >= 60);
        CHECK(block->linkState == LinkState::Resolved);
        CHECK(*image->ReadFile("/links/block") == quest);

        // A link to a directory, and a path through it.
        const auto directory = image->Stat("/links/directory");
        REQUIRE(directory.has_value());
        CHECK(directory->kind == FileKind::Directory);
        CHECK(directory->isSymlink);
        CHECK(*image->ReadFile("/links/directory/Example Quest.sfc") == quest);
        CHECK(image->ListDirectory("/links/directory")->size() == 4);

        // Failures are results: the entry is there, with its state.
        const auto dangling = image->Stat("/links/dangling");
        REQUIRE(dangling.has_value());
        CHECK(dangling->kind == FileKind::Missing);
        CHECK(dangling->isSymlink);
        CHECK(dangling->linkState == LinkState::Broken);
        CHECK(dangling->linkTarget == "../roms/missing.sfc");
        CHECK(image->Stat("/links/loopA")->linkState == LinkState::Loop);
        CHECK(image->Stat("/links/loopB")->linkState == LinkState::Loop);
        CHECK(image->Stat("/links/self")->linkState == LinkState::Loop);
        // chain3 is followed through eight links, chain2 would need nine.
        CHECK(image->Stat("/links/chain3")->linkState == LinkState::Resolved);
        CHECK(*image->ReadFile("/links/chain3") == sample);
        CHECK(image->Stat("/links/chain2")->linkState == LinkState::TooDeep);
        CHECK(image->Stat("/links/chain1")->linkState == LinkState::TooDeep);
        CHECK(image->Stat("/links/chain10")->linkState == LinkState::Resolved);
        // A broken link in the middle of a path.
        const auto beyond = image->Stat("/links/dangling/x");
        REQUIRE(beyond.has_value());
        CHECK(beyond->kind == FileKind::Missing);
        CHECK(beyond->linkState == LinkState::Broken);
        CHECK_FALSE(image->Exists("/links/dangling"));
        CHECK_FALSE(image->IsFile("/links/loopA"));

        // They cannot be opened, and say why.
        CHECK_FALSE(image->OpenFile("/links/dangling").has_value());
        CHECK_FALSE(image->OpenFile("/links/loopA").has_value());
        CHECK_FALSE(image->OpenFile("/links/directory").has_value());

        // A directory listing shows every link, resolved or not.
        const auto links = image->ListDirectory("/links");
        REQUIRE(links.has_value());
        std::size_t linkEntries = 0;
        for (const TestShareEntry& entry : fixture.Tree().Entries())
        {
            if (entry.isSymlink)
                ++linkEntries;
        }
        CHECK(links->size() == linkEntries);
        for (const FileEntry& entry : *links)
        {
            CHECK(entry.isSymlink);
            CHECK(entry.linkState != LinkState::None);
        }
        const auto loopA = std::ranges::find(*links, "loopA", &FileEntry::name);
        REQUIRE(loopA != links->end());
        CHECK(loopA->linkState == LinkState::Loop);
        CHECK(loopA->linkTarget == "loopB");
        const auto danglingEntry = std::ranges::find(*links, "dangling", &FileEntry::name);
        REQUIRE(danglingEntry != links->end());
        CHECK(danglingEntry->kind == FileKind::Missing);
        CHECK(danglingEntry->linkState == LinkState::Broken);
    }
}

TEST_CASE("Ext4FileSystem::ResolvePath answers every case of a lookup")
{
    TestImageFixture fixture("Ext4Resolve", 4096);
    const auto image = OpenImage(fixture);
    const Ext4FileSystem& fs = image->Share();

    const auto root = fs.ResolvePath("/");
    REQUIRE(root.has_value());
    CHECK(root->status == Ext4PathStatus::Found);
    CHECK(root->inode.number == 2);
    CHECK(root->inode.IsDirectory());
    CHECK(root->resolvedPath == "/");

    // "." and ".." and repeated slashes; ".." at the root stays there.
    CHECK(fs.ResolvePath("//roms/./snes/../nes/Sample Game.nes")->status == Ext4PathStatus::Found);
    CHECK(fs.ResolvePath("/../../roms")->resolvedPath == "/roms");

    CHECK(fs.ResolvePath("/roms/nothing")->status == Ext4PathStatus::NotFound);
    CHECK(fs.ResolvePath("/roms/empty.txt/below")->status == Ext4PathStatus::NotADirectory);

    // The final link is not followed on request, and then it is the link's own inode.
    const auto link = fs.ResolvePath("/links/fast", false);
    REQUIRE(link.has_value());
    CHECK(link->status == Ext4PathStatus::Found);
    CHECK(link->inode.IsSymlink());
    CHECK(link->finalIsSymlink);
    CHECK(link->resolvedPath == "/links/fast");
    const auto followed = fs.ResolvePath("/links/fast");
    CHECK(followed->inode.IsRegularFile());
    CHECK(followed->resolvedPath == "/roms/snes/Example Quest.sfc");
    CHECK(fs.ReadLinkTarget(link->inode).value() == "../roms/snes/Example Quest.sfc");

    CHECK(fs.ResolvePath("/links/dangling")->status == Ext4PathStatus::BrokenLink);
    CHECK(fs.ResolvePath("/links/loopA")->status == Ext4PathStatus::LinkLoop);
    CHECK(fs.ResolvePath("/links/self")->status == Ext4PathStatus::LinkLoop);
    CHECK(fs.ResolvePath("/links/chain1")->status == Ext4PathStatus::LinkTooDeep);
    // Not following the link at the end still finds a looping link itself.
    CHECK(fs.ResolvePath("/links/loopA", false)->status == Ext4PathStatus::Found);
}

TEST_CASE("files stream to a sink in blocks, with a cancel check")
{
    TestImageFixture fixture("Ext4Stream", 4096);
    const auto image = OpenImage(fixture);
    const std::vector<std::byte>& large = BytesOf(fixture, "/roms/big/Large File.bin");

    struct BlockSink : GenericData::IByteSink
    {
        std::vector<std::size_t> sizes;
        std::vector<std::byte> bytes;
        std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override
        {
            sizes.push_back(block.size());
            bytes.insert(bytes.end(), block.begin(), block.end());
            return {};
        }
    };
    BlockSink sink;
    const auto copied = image->CopyFileTo("/roms/big/Large File.bin", sink, 100000);
    REQUIRE(copied.has_value());
    CHECK(*copied == large.size());
    CHECK(sink.bytes == large);
    REQUIRE(sink.sizes.size() == 15);
    CHECK(std::all_of(sink.sizes.begin(), sink.sizes.end() - 1, [](std::size_t s) { return s == 100000; }));
    CHECK(sink.sizes.back() == 1500000 - 14 * 100000);

    // A block size that is not a multiple of the file system block size.
    BlockSink odd;
    REQUIRE(image->CopyFileTo("/roms/big/Large File.bin", odd, 777).has_value());
    CHECK(odd.bytes == large);

    CHECK_FALSE(image->CopyFileTo("/roms/big/Large File.bin", sink, 0).has_value());

    // Cancelled after three blocks (the sink raises the flag).
    std::atomic<bool> cancel {false};
    struct CancellingSink : BlockSink
    {
        std::atomic<bool>* flag = nullptr;
        std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override
        {
            auto result = BlockSink::Write(block);
            if (sizes.size() == 3)
                flag->store(true);
            return result;
        }
    };
    CancellingSink partial;
    partial.flag = &cancel;
    const auto cancelled = image->CopyFileTo("/roms/big/Large File.bin", partial, 100000, &cancel);
    REQUIRE_FALSE(cancelled.has_value());
    CHECK(cancelled.error().Message().find("cancelled") != std::string_view::npos);
    CHECK(partial.sizes.size() == 3);

    // A sink that fails stops the copy and its Error is the result.
    struct FailingSink : GenericData::IByteSink
    {
        std::expected<void, GenericData::Error> Write(std::span<const std::byte>) override { return std::unexpected(GenericData::Error("disk full")); }
    };
    FailingSink failing;
    const auto failed = image->CopyFileTo("/roms/big/Large File.bin", failing);
    REQUIRE_FALSE(failed.has_value());
    CHECK(failed.error().Message() == "disk full");

    // Reading a whole file into memory has a limit and is refused before reading.
    const auto limited = image->ReadFile("/roms/big/Large File.bin", 1000);
    REQUIRE_FALSE(limited.has_value());
    CHECK(limited.error().Message().find("limit") != std::string_view::npos);
    CHECK_FALSE(image->ReadFile("/roms/nothing").has_value());
    CHECK_FALSE(image->ReadFile("/roms").has_value());
}

TEST_CASE("reads at any offset of a file give the same bytes")
{
    TestImageFixture fixture("Ext4RandomReads", 1024);
    const auto image = OpenImage(fixture);
    const auto source = image->OpenFile("/roms/fragmented/Scattered.bin");
    REQUIRE(source.has_value());
    const std::vector<std::byte>& expected = BytesOf(fixture, "/roms/fragmented/Scattered.bin");
    CHECK((*source)->Size() == expected.size());
    std::vector<std::byte> buffer(3000);
    for (const std::uint64_t offset : {0ull, 1ull, 1023ull, 1024ull, 1025ull, 5000ull, 37999ull, 39000ull})
    {
        const auto read = (*source)->Read(offset, buffer);
        REQUIRE(read.has_value());
        const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), expected.size() - offset));
        CHECK(*read == want);
        CHECK(std::equal(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(want), expected.begin() + static_cast<std::ptrdiff_t>(offset)));
    }
    CHECK((*source)->Read(40000, buffer).value() == 0);
    CHECK((*source)->Read(1ull << 40, buffer).value() == 0);
}
