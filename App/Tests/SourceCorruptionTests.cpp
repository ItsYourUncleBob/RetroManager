// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "Sources/DiskImage.h"
#include "Support/TestBytes.h"
#include "Support/TestImageFixture.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// A copy of the test disk that can be damaged at ext4 offsets and opened.
class DamagedImage
{
public:
    explicit DamagedImage(const TestImageFixture& fixture) : m_fixture(fixture), m_bytes(fixture.Disk().bytes), m_shareOffset(fixture.Disk().shareOffset) {}

    // Writes into the SHARE partition.
    void Put32(std::uint64_t offset, std::uint32_t value) { TestBytes::Put32(m_bytes, m_shareOffset + offset, value); }
    void Put16(std::uint64_t offset, std::uint16_t value) { TestBytes::Put16(m_bytes, m_shareOffset + offset, value); }
    std::uint32_t Get32(std::uint64_t offset) const { return TestBytes::Get32(m_bytes, m_shareOffset + offset); }
    void Put8(std::uint64_t offset, std::uint8_t value) { m_bytes[m_shareOffset + offset] = static_cast<std::byte>(value); }

    // The first physical block of a file or directory with a single extent in the inode.
    std::uint64_t FirstBlock(const std::string& path) const
    {
        return TestBytes::Get32(m_fixture.Ext4().bytes, m_fixture.Ext4().InodeOffset(path) + 0x28 + 12 + 8);
    }
    std::uint64_t InodeAt(const std::string& path) const { return m_fixture.Ext4().InodeOffset(path); }
    std::uint32_t BlockSize() const { return m_fixture.Ext4().blockSize; }

    std::expected<std::unique_ptr<DiskImage>, GenericData::Error> Open()
    {
        return DiskImage::Open(m_fixture.WriteVariant("Damaged.img", m_bytes));
    }
    std::expected<std::unique_ptr<DiskImage>, GenericData::Error> OpenTruncated(std::uint64_t size)
    {
        std::vector<std::byte> cut(m_bytes.begin(), m_bytes.begin() + static_cast<std::ptrdiff_t>(size));
        return DiskImage::Open(m_fixture.WriteVariant("Truncated.img", cut));
    }

private:
    const TestImageFixture& m_fixture;
    std::vector<std::byte> m_bytes;
    std::uint64_t m_shareOffset;
};

bool Contains(const GenericData::Error& error, std::string_view text)
{
    return error.Message().find(text) != std::string_view::npos;
}

} // namespace

TEST_CASE("a damaged superblock stops the image from opening, naming the field")
{
    TestImageFixture fixture("CorruptSuper", 4096);
    struct Case
    {
        std::uint64_t offset; // in the superblock
        bool wide;
        std::uint32_t value;
        const char* message;
    };
    const Case cases[] = {
        {0x38, false, 0, "magic"},
        {0x18, true, 9, "block size exponent"},
        {0x04, true, 0x7FFFFFFF, "truncated image"},
        {0x20, true, 0, "blocks per group"},
        {0x20, true, 0xFFFFFF, "blocks per group"},
        {0x28, true, 0, "inodes per group"},
        {0x58, false, 100, "inode size"},
        {0x00, true, 0xFFFFFFFF, "inode count"},
        {0x00, true, 1, "inode count"},
        {0x14, true, 0x7FFFFFFF, "block count"},
        // meta_bg is not supported.
        {0x60, true, 0x0002 | 0x0040 | 0x0010, "unsupported incompatible"},
    };
    for (const Case& c : cases)
    {
        INFO("superblock offset " << c.offset << ": expecting '" << c.message << "'");
        DamagedImage damaged(fixture);
        if (c.wide)
            damaged.Put32(1024 + c.offset, c.value);
        else
            damaged.Put16(1024 + c.offset, static_cast<std::uint16_t>(c.value));
        const auto image = damaged.Open();
        REQUIRE_FALSE(image.has_value());
        CHECK(Contains(image.error(), c.message));
    }
}

TEST_CASE("a 64-bit file system with an impossible descriptor size fails to open")
{
    TestImageFixture fixture("CorruptDescSize", 1024, true);
    DamagedImage damaged(fixture);
    damaged.Put16(1024 + 0xFE, 16);
    const auto image = damaged.Open();
    REQUIRE_FALSE(image.has_value());
    CHECK(Contains(image.error(), "group descriptor size"));
}

TEST_CASE("a truncated image is reported, not read past its end")
{
    TestImageFixture fixture("CorruptTruncated", 4096);
    const std::uint64_t shareOffset = fixture.Disk().shareOffset;
    for (const std::uint64_t size : {shareOffset + 512, shareOffset + 1024 * 1024, shareOffset + fixture.Disk().shareLength - 4096})
    {
        INFO("image cut to " << size << " bytes");
        DamagedImage damaged(fixture);
        const auto image = damaged.OpenTruncated(size);
        REQUIRE_FALSE(image.has_value());
        // The primary GPT still reads, but the SHARE partition is not all there.
        CHECK((Contains(image.error(), "truncated") || Contains(image.error(), "not a GPT")));
    }
    // Cut inside the GPT area, and almost nothing left.
    DamagedImage damaged(fixture);
    CHECK_FALSE(damaged.OpenTruncated(3 * 512).has_value());
    CHECK_FALSE(damaged.OpenTruncated(10).has_value());
}

TEST_CASE("a damaged group descriptor is found when an inode in that group is read")
{
    TestImageFixture fixture("CorruptGroup", 4096);
    DamagedImage damaged(fixture);
    damaged.Put32(fixture.Ext4().groupDescriptorOffset + 0x08, 0xFFFFFFF0u); // inode table of group 0
    const auto image = damaged.Open();
    REQUIRE(image.has_value());
    const auto stat = (*image)->Stat("/");
    REQUIRE_FALSE(stat.has_value());
    CHECK(Contains(stat.error(), "inode table"));
    CHECK_FALSE((*image)->IsDirectory("/"));
    CHECK_FALSE((*image)->ListDirectory("/roms").has_value());
}

TEST_CASE("a damaged extent tree gives an Error that names the inode")
{
    TestImageFixture fixture("CorruptExtents", 4096);
    const std::string file = "/roms/nes/Sample Game.nes";
    struct Case
    {
        std::uint64_t offset; // from the inode
        bool wide;
        std::uint32_t value;
        const char* message;
    };
    const Case cases[] = {
        {0x28, false, 0, "extent tree magic"},               // eh_magic
        {0x28 + 2, false, 2000, "do not fit"},               // eh_entries
        {0x28 + 6, false, 9, "depth"},                       // eh_depth
        {0x28 + 12 + 8, true, 0x7FFFFFFF, "outside the file system"}, // ee_start_lo
        {0x28 + 12 + 4, false, 0, "length 0"},               // ee_len
        {0x20, true, 0, "old block map"},                    // i_flags without the extents flag
    };
    for (const Case& c : cases)
    {
        INFO("inode offset " << c.offset << ": expecting '" << c.message << "'");
        DamagedImage damaged(fixture);
        if (c.wide)
            damaged.Put32(damaged.InodeAt(file) + c.offset, c.value);
        else
            damaged.Put16(damaged.InodeAt(file) + c.offset, static_cast<std::uint16_t>(c.value));
        const auto image = damaged.Open();
        REQUIRE(image.has_value());
        const auto source = (*image)->OpenFile(file);
        REQUIRE_FALSE(source.has_value());
        CHECK(Contains(source.error(), c.message));
        CHECK(Contains(source.error(), "inode"));
        // The damage is local: the rest of the image still reads.
        CHECK((*image)->IsFile("/roms/snes/Example Quest.sfc"));
        CHECK((*image)->ReadFile("/roms/snes/Example Quest.sfc").has_value());
    }
}

TEST_CASE("a damaged extent index leaf is found when the extents are read")
{
    TestImageFixture fixture("CorruptIndex", 4096);
    const std::string file = "/roms/fragmented/Scattered.bin"; // 10 extents: an index node and one leaf block
    DamagedImage damaged(fixture);
    // The index entry: ei_leaf_lo points far outside the file system.
    damaged.Put32(damaged.InodeAt(file) + 0x28 + 12 + 4, 0x7FFFFFFF);
    const auto image = damaged.Open();
    REQUIRE(image.has_value());
    const auto source = (*image)->OpenFile(file);
    REQUIRE_FALSE(source.has_value());
    CHECK(Contains(source.error(), "outside the file system"));

    // The leaf block with a damaged magic.
    DamagedImage leafDamaged(fixture);
    const std::uint32_t leaf = TestBytes::Get32(fixture.Ext4().bytes, fixture.Ext4().InodeOffset(file) + 0x28 + 12 + 4);
    leafDamaged.Put16(static_cast<std::uint64_t>(leaf) * 4096, 0x1234);
    const auto second = leafDamaged.Open();
    REQUIRE(second.has_value());
    const auto leafSource = (*second)->OpenFile(file);
    REQUIRE_FALSE(leafSource.has_value());
    CHECK(Contains(leafSource.error(), "extent tree magic"));
}

TEST_CASE("a damaged directory block is reported with its block number")
{
    TestImageFixture fixture("CorruptDirectory", 4096);
    const std::uint64_t rootBlock = DamagedImage(fixture).FirstBlock("/");
    const std::uint64_t at = rootBlock * 4096;
    struct Case
    {
        std::uint64_t offset;
        bool wide;
        std::uint32_t value;
        const char* message;
    };
    const Case cases[] = {
        {4, false, 0, "record length"},          // "." has rec_len 0
        {4, false, 6, "record length"},          // not a multiple of 4 and too small
        {4, false, 8000, "record length"},       // past the end of the block
        {0, true, 0x7FFFFFFF, "does not exist"}, // "." names an inode that is not there
        {6, false, 200, "name length"},          // name_len (and file_type) too long for the record
        {24 + 8, false, '/', "'/' or NUL"},      // first character of the third entry
    };
    for (const Case& c : cases)
    {
        INFO("directory offset " << c.offset << ": expecting '" << c.message << "'");
        DamagedImage damaged(fixture);
        if (c.wide)
            damaged.Put32(at + c.offset, c.value);
        else if (c.offset == 6)
            damaged.Put8(at + c.offset, 200);
        else if (c.offset == 24 + 8)
            damaged.Put8(at + c.offset, '/');
        else
            damaged.Put16(at + c.offset, static_cast<std::uint16_t>(c.value));
        const auto image = damaged.Open();
        REQUIRE(image.has_value());
        const auto listing = (*image)->ListDirectory("/");
        REQUIRE_FALSE(listing.has_value());
        CHECK(Contains(listing.error(), c.message));
        CHECK(Contains(listing.error(), std::to_string(rootBlock)));
        // A lookup through the damaged directory fails the same way and does not crash.
        CHECK_FALSE((*image)->Stat("/roms/snes").has_value());
    }
}

TEST_CASE("a size on disk that is far too large is not trusted")
{
    TestImageFixture fixture("CorruptSize", 4096);
    DamagedImage damaged(fixture);
    const std::string file = "/roms/nes/Sample Game.nes";
    damaged.Put32(damaged.InodeAt(file) + 0x6C, 0x10); // i_size_high: a 64 GB file
    const auto image = damaged.Open();
    REQUIRE(image.has_value());
    CHECK((*image)->FileSize(file) == (0x10ll << 32) + 5000);
    const auto bytes = (*image)->ReadFile(file);
    REQUIRE_FALSE(bytes.has_value());
    CHECK(Contains(bytes.error(), "limit"));
    // Streaming reads what is mapped and zeros for the rest, never past the partition: ask only for the first block.
    const auto source = (*image)->OpenFile(file);
    REQUIRE(source.has_value());
    std::vector<std::byte> buffer(100);
    CHECK((*source)->Read(0, buffer).value() == 100);
    CHECK(std::equal(buffer.begin(), buffer.end(), fixture.Tree().Find(file)->bytes.begin()));
}

TEST_CASE("a directory that is a link loop through damage is not followed forever")
{
    // The root directory entry "roms" is made to name the root inode itself: a loop of directories, not of links. Lookups terminate
    // because a path has a finite number of parts.
    TestImageFixture fixture("CorruptDirLoop", 4096);
    DamagedImage damaged(fixture);
    const std::uint64_t at = damaged.FirstBlock("/") * 4096;
    damaged.Put32(at + 24, 2); // the third entry (roms) now has inode 2
    const auto image = damaged.Open();
    REQUIRE(image.has_value());
    CHECK((*image)->IsDirectory("/roms/roms/roms/roms"));
    // A tree walk of such an image would not end; the depth limit gives a bounded walk.
    CHECK((*image)->ListDirectory("/roms").has_value());
}
