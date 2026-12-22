// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

#include "BlockHasher.h"
#include "Hashing/RomHasher.h"
#include "MemoryReadSource.h"
#include "Support/TestBytes.h"
#include "Support/TestTreeSources.h"
#include "Support/TestZipWriter.h"
#include "ZipReader.h"

using namespace RetroManager;
using namespace RetroManagerTests;
using GenericData::BlockHasher;
using GenericData::MemoryReadSource;

namespace
{

// The hashes of the bytes by the library's own hasher.
GenericData::HashResult Reference(const std::vector<std::byte>& bytes)
{
    BlockHasher hasher;
    hasher.Update(bytes);
    return hasher.Result();
}

RomHashResult HashBytes(const std::vector<std::byte>& bytes, const std::string& name, const RomHashOptions& options = {})
{
    MemoryReadSource source(bytes);
    auto result = RomHasher::Hash(source, name, options);
    REQUIRE_MESSAGE(result.has_value(), result.error().ToString());
    return std::move(*result);
}

// Counts reads and remembers the biggest one.
class CountingSource : public GenericData::IReadSource
{
public:
    explicit CountingSource(GenericData::IReadSource& inner) : m_inner(inner) {}
    std::uint64_t Size() const override { return m_inner.Size(); }
    std::expected<std::size_t, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> buffer) override
    {
        largest = std::max(largest, buffer.size());
        return m_inner.Read(offset, buffer);
    }
    std::size_t largest = 0;

private:
    GenericData::IReadSource& m_inner;
};

} // namespace

TEST_CASE("the hashes of known bytes are the known answers")
{
    const RomHashResult abc = HashBytes(TestBytes::FromText("abc"), "abc.bin");
    CHECK(abc.hashes.crc32 == "352441c2");
    CHECK(abc.hashes.md5 == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(abc.hashes.sha1 == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(abc.hashes.size == 3);
    CHECK(abc.fileSize == 3);
    CHECK(abc.hashed == RomHashedPart::File);
    CHECK(abc.entryName.empty());
    CHECK(abc.problem.empty());

    const RomHashResult empty = HashBytes({}, "empty.bin");
    CHECK(empty.hashes.crc32 == "00000000");
    CHECK(empty.hashes.md5 == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK(empty.hashes.sha1 == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(HashBytes(TestBytes::FromText("123456789"), "x.nes").hashes.crc32 == "cbf43926");
}

TEST_CASE("a zip with one file entry is hashed by the entry's bytes")
{
    const std::vector<std::byte> inner = TestBytes::FromText("abc");
    for (const bool deflated : {false, true})
    {
        INFO(std::string(deflated ? "deflated" : "stored"));
        const std::vector<std::byte> zip = TestZipWriter::SingleEntry("Inner Game.sfc", inner, deflated);
        const RomHashResult result = HashBytes(zip, "Example Game.zip");
        CHECK(result.hashed == RomHashedPart::ZipEntry);
        CHECK(result.entryName == "Inner Game.sfc");
        CHECK(result.hashes.crc32 == "352441c2");
        CHECK(result.hashes.md5 == "900150983cd24fb0d6963f7d28e17f72");
        CHECK(result.hashes.sha1 == "a9993e364706816aba3e25717850c26c9cd0d89d");
        CHECK(result.hashes.size == 3);
        CHECK(result.fileSize == zip.size());
        CHECK(result.problem.empty());
        // The extension is not case sensitive; the name may be a path.
        CHECK(HashBytes(zip, "/roms/snes/Example Game.ZIP").hashed == RomHashedPart::ZipEntry);
        // Another extension is hashed as a file, even when the bytes are a zip.
        CHECK(HashBytes(zip, "Example Game.7z").hashed == RomHashedPart::File);
    }
}

TEST_CASE("folder entries do not count, several file entries mean the file is hashed")
{
    const std::vector<std::byte> a = TestBytes::Pattern(500, 1);
    const std::vector<std::byte> b = TestBytes::Pattern(600, 2);

    TestZipItem folder;
    folder.name = "sub/";
    folder.isDirectory = true;
    TestZipItem fileA;
    fileA.name = "sub/a.bin";
    fileA.bytes = a;
    TestZipItem fileB;
    fileB.name = "b.bin";
    fileB.bytes = b;

    const std::vector<std::byte> one = TestZipWriter::Build({folder, fileA});
    const RomHashResult oneResult = HashBytes(one, "one.zip");
    CHECK(oneResult.hashed == RomHashedPart::ZipEntry);
    CHECK(oneResult.entryName == "sub/a.bin");
    CHECK(oneResult.hashes.sha1 == Reference(a).sha1);

    const std::vector<std::byte> two = TestZipWriter::Build({fileA, fileB});
    const RomHashResult twoResult = HashBytes(two, "two.zip");
    CHECK(twoResult.hashed == RomHashedPart::File);
    CHECK(twoResult.problem.empty());
    CHECK(twoResult.hashes.sha1 == Reference(two).sha1);
    CHECK(twoResult.hashes.size == two.size());

    const std::vector<std::byte> none = TestZipWriter::Build({});
    const RomHashResult noneResult = HashBytes(none, "none.zip");
    CHECK(noneResult.hashed == RomHashedPart::File);
    CHECK(noneResult.hashes.sha1 == Reference(none).sha1);
}

TEST_CASE("a corrupt zip is hashed as a file and the problem is recorded")
{
    const std::vector<std::byte> inner = TestBytes::Pattern(2000, 7);
    const std::vector<std::byte> zip = TestZipWriter::SingleEntry("Inner.bin", inner);

    // Cut off: no central directory.
    const std::vector<std::byte> truncated(zip.begin(), zip.begin() + static_cast<std::ptrdiff_t>(zip.size() / 2));
    const RomHashResult cut = HashBytes(truncated, "cut.zip");
    CHECK(cut.hashed == RomHashedPart::File);
    CHECK_FALSE(cut.problem.empty());
    CHECK(cut.hashes.sha1 == Reference(truncated).sha1);

    // A flipped byte in the data: the entry's CRC does not match.
    std::vector<std::byte> flipped = zip;
    flipped[30 + 9 + 100] ^= std::byte{0x40};
    const RomHashResult bad = HashBytes(flipped, "flipped.zip");
    CHECK(bad.hashed == RomHashedPart::File);
    CHECK(bad.problem.find("damaged") != std::string::npos);
    CHECK(bad.hashes.sha1 == Reference(flipped).sha1);
    CHECK(bad.hashes.size == flipped.size());

    // Not a zip at all.
    const std::vector<std::byte> text = TestBytes::FromText("this is not a zip file");
    const RomHashResult notZip = HashBytes(text, "fake.zip");
    CHECK(notZip.hashed == RomHashedPart::File);
    CHECK_FALSE(notZip.problem.empty());
    CHECK(notZip.hashes.md5 == Reference(text).md5);

    // The same bytes under another name have no problem: only a ".zip" is looked into.
    CHECK(HashBytes(text, "fake.bin").problem.empty());
}

TEST_CASE("an entry larger than the stream block is streamed, not loaded")
{
    const std::vector<std::byte> inner = TestBytes::Pattern(700000, 9);
    for (const bool deflated : {false, true})
    {
        INFO(std::string(deflated ? "deflated" : "stored"));
        const std::vector<std::byte> zip = TestZipWriter::SingleEntry("Large.bin", inner, deflated);
        MemoryReadSource memory(zip);
        CountingSource source(memory);
        const auto result = RomHasher::Hash(source, "Large.zip");
        REQUIRE(result.has_value());
        CHECK(result->hashed == RomHashedPart::ZipEntry);
        const GenericData::HashResult expected = Reference(inner);
        CHECK(result->hashes.crc32 == expected.crc32);
        CHECK(result->hashes.md5 == expected.md5);
        CHECK(result->hashes.sha1 == expected.sha1);
        CHECK(result->hashes.size == inner.size());
        // No single read asked for the whole entry.
        CHECK(source.largest < inner.size() / 2);
    }
}

TEST_CASE("progress adds up to the size of the file and cancel stops the hashing")
{
    const std::vector<std::byte> inner = TestBytes::Pattern(300000, 4);
    const std::vector<std::byte> zip = TestZipWriter::SingleEntry("Inner.bin", inner, true);
    for (const std::vector<std::byte>* bytes : {&inner, &zip})
    {
        std::atomic<std::uint64_t> done {0};
        RomHashOptions options;
        options.bytesDone = &done;
        const RomHashResult result = HashBytes(*bytes, bytes == &zip ? "a.zip" : "a.bin", options);
        CHECK(done.load() == bytes->size());
        CHECK(result.fileSize == bytes->size());
    }

    // A damaged entry that failed after delivering its blocks still leaves the total at the file size.
    std::vector<std::byte> flipped = TestZipWriter::SingleEntry("Inner.bin", inner);
    flipped[30 + 9 + 1000] ^= std::byte{1};
    std::atomic<std::uint64_t> done {0};
    RomHashOptions options;
    options.bytesDone = &done;
    CHECK(HashBytes(flipped, "b.zip", options).hashed == RomHashedPart::File);
    CHECK(done.load() == flipped.size());

    const std::atomic<bool> cancel {true};
    RomHashOptions cancelled;
    cancelled.cancel = &cancel;
    MemoryReadSource source(inner);
    const auto result = RomHasher::Hash(source, "a.bin", cancelled);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().Message() == "Cancelled");
}

TEST_CASE("arcade systems are not hashed")
{
    RetroSystemInfo arcade;
    arcade.id = "mame";
    arcade.isArcade = true;
    RetroSystemInfo console;
    console.id = "snes";
    CHECK_FALSE(RomHasher::ShouldHash(arcade));
    CHECK(RomHasher::ShouldHash(console));
}

TEST_CASE("a file inside a disk image is hashed and read as a zip through the library's classes")
{
    const std::vector<std::byte> game = TestBytes::Pattern(120000, 21);
    const std::vector<std::byte> zip = TestZipWriter::SingleEntry("Inner Game.sfc", game);
    TestShareTree tree;
    tree.AddFile("/roms/snes/Plain.sfc", game);
    tree.AddFile("/roms/snes/Packed.zip", zip);
    TestTreeSources sources("HashInImage", tree);
    const GenericData::HashResult expected = Reference(game);

    for (const bool image : {false, true})
    {
        INFO(std::string(image ? "disk image" : "folder"));
        const auto source = image ? sources.OpenImage() : sources.OpenFolder();

        auto plain = source->OpenFile("/roms/snes/Plain.sfc");
        REQUIRE(plain.has_value());
        // BlockHasher works on the file directly.
        const auto direct = BlockHasher::Compute(**plain);
        REQUIRE(direct.has_value());
        CHECK(direct->sha1 == expected.sha1);
        const auto viaHasher = RomHasher::Hash(**plain, "Plain.sfc");
        REQUIRE(viaHasher.has_value());
        CHECK(viaHasher->hashes.crc32 == expected.crc32);

        // So does ZipReader.
        auto packed = source->OpenFile("/roms/snes/Packed.zip");
        REQUIRE(packed.has_value());
        auto reader = GenericData::ZipReader::Open(**packed);
        REQUIRE_MESSAGE(reader.has_value(), reader.error().ToString());
        REQUIRE(reader->Entries().size() == 1);
        CHECK(reader->Entries()[0].name == "Inner Game.sfc");
        const auto entry = reader->ReadEntry(0);
        REQUIRE(entry.has_value());
        CHECK(*entry == game);

        auto again = source->OpenFile("/roms/snes/Packed.zip");
        const auto zipped = RomHasher::Hash(**again, "Packed.zip");
        REQUIRE(zipped.has_value());
        CHECK(zipped->hashed == RomHashedPart::ZipEntry);
        CHECK(zipped->hashes.md5 == expected.md5);
    }
}
