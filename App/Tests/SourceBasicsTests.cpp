// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <functional>
#include <thread>
#include <vector>

#include "Sources/CheckedMath.h"
#include "Sources/Crc32.h"
#include "Sources/ImageFile.h"
#include "Sources/ImageRegion.h"
#include "Sources/SharePath.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

// One reader thread: 300 reads at scattered offsets, each compared with the source bytes.
void ReadRanges(const ImageFile& file, const std::vector<std::byte>& data, std::atomic<int>& failures, int thread)
{
    std::vector<std::byte> buffer(1000);
    for (int i = 0; i < 300; ++i)
    {
        const std::uint64_t offset = static_cast<std::uint64_t>((i * 7919 + thread * 104729) % 199000);
        if (!file.Read(offset, buffer) || !std::equal(buffer.begin(), buffer.end(), data.begin() + static_cast<std::ptrdiff_t>(offset)))
            ++failures;
    }
}

} // namespace

TEST_CASE("Crc32 matches the standard check value")
{
    const std::vector<std::byte> text = TestBytes::FromText("123456789");
    CHECK(Crc32::Compute(text) == 0xCBF43926u);
    CHECK(Crc32::Compute({}) == 0u);
}

TEST_CASE("CheckedMath reports overflow instead of wrapping")
{
    CHECK(CheckedMath::Add(1, 2) == 3u);
    CHECK_FALSE(CheckedMath::Add(~0ull, 1).has_value());
    CHECK(CheckedMath::Multiply(1ull << 20, 1ull << 20) == (1ull << 40));
    CHECK_FALSE(CheckedMath::Multiply(1ull << 40, 1ull << 40).has_value());
    CHECK(CheckedMath::Multiply(0, ~0ull) == 0u);
}

TEST_CASE("SharePath cleans, splits and joins")
{
    CHECK(SharePath::Clean("") == "/");
    CHECK(SharePath::Clean("roms//snes/./x.sfc") == "/roms/snes/x.sfc");
    CHECK(SharePath::Clean("/roms/snes/../nes/") == "/roms/nes");
    CHECK(SharePath::Clean("/../../roms") == "/roms");
    CHECK(SharePath::Join("/roms/snes", "./images/a.png") == "/roms/snes/images/a.png");
    CHECK(SharePath::Join("/roms/snes", "../nes/b.nes") == "/roms/nes/b.nes");
    CHECK(SharePath::Parent("/roms/snes/x.sfc") == "/roms/snes");
    CHECK(SharePath::Parent("/roms") == "/");
    CHECK(SharePath::Parent("/") == "/");
    CHECK(SharePath::FileName("/roms/snes/x.sfc") == "x.sfc");
    CHECK(SharePath::FileName("/") == "");
}

TEST_CASE("ImageFile reads ranges and refuses everything outside the file")
{
    TestFolder folder("ImageFileTests");
    const std::filesystem::path path = folder.Path() / "Data.bin";
    const std::vector<std::byte> data = TestBytes::Pattern(10000, 1);
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    auto file = ImageFile::Open(path);
    REQUIRE(file.has_value());
    CHECK((*file)->Size() == 10000);

    std::vector<std::byte> buffer(100);
    REQUIRE((*file)->Read(5000, buffer).has_value());
    CHECK(std::equal(buffer.begin(), buffer.end(), data.begin() + 5000));
    // The last bytes are readable; one more is not.
    REQUIRE((*file)->Read(9900, buffer).has_value());
    const auto beyond = (*file)->Read(9901, buffer);
    REQUIRE_FALSE(beyond.has_value());
    CHECK(beyond.error().Message().find("beyond the end") != std::string_view::npos);
    // An offset that would overflow 64 bits.
    CHECK_FALSE((*file)->Read(~0ull - 10, buffer).has_value());

    const auto missing = ImageFile::Open(folder.Path() / "Missing.bin");
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().Message().find("Missing.bin") != std::string_view::npos);
}

TEST_CASE("ImageRegion rebases offsets and checks them against its length")
{
    TestFolder folder("ImageRegionTests");
    const std::filesystem::path path = folder.Path() / "Data.bin";
    const std::vector<std::byte> data = TestBytes::Pattern(4096, 2);
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    auto file = ImageFile::Open(path);
    REQUIRE(file.has_value());
    const ImageRegion region(**file, 1000, 500);
    const auto bytes = region.Read(10, 20, "test bytes");
    REQUIRE(bytes.has_value());
    CHECK(std::equal(bytes->begin(), bytes->end(), data.begin() + 1010));
    CHECK(region.Read(480, 20, "test bytes").has_value());
    const auto outside = region.Read(481, 20, "test bytes");
    REQUIRE_FALSE(outside.has_value());
    CHECK(outside.error().Message().starts_with("test bytes:"));
    // A size that would be gigabytes is refused before anything is allocated.
    CHECK_FALSE(region.Read(0, 1ull << 40, "huge").has_value());
    CHECK_FALSE(ImageRegion().Read(0, 1, "no image").has_value());
}

TEST_CASE("ImageFile can be read from several threads at once")
{
    TestFolder folder("ImageFileThreads");
    const std::filesystem::path path = folder.Path() / "Data.bin";
    const std::vector<std::byte> data = TestBytes::Pattern(200000, 3);
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    auto file = ImageFile::Open(path);
    REQUIRE(file.has_value());
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t)
        threads.emplace_back(&ReadRanges, std::cref(**file), std::cref(data), std::ref(failures), t);
    for (std::thread& thread : threads)
        thread.join();
    CHECK(failures.load() == 0);
}
