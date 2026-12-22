#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace RetroManagerTests
{

// One entry of a test zip.
struct TestZipItem
{
    std::string name;
    std::vector<std::byte> bytes;
    // A folder entry (the name should end in '/'); bytes are ignored.
    bool isDirectory = false;
    // False: stored (method 0). True: deflated (method 8) as a raw deflate stream of stored blocks, which is a valid deflate stream
    // that needs no compressor, so the reader's inflate path is used.
    bool deflated = false;
};

// Writes small zip archives byte by byte for the tests (miniz is private to the library): central directory, CRC-32 from the
// library. Made-up content only.
class TestZipWriter
{
public:
    TestZipWriter() = delete;

    static std::vector<std::byte> Build(const std::vector<TestZipItem>& items);
    // A zip with one stored file entry.
    static std::vector<std::byte> SingleEntry(const std::string& name, const std::vector<std::byte>& bytes, bool deflated = false);
};

} // namespace RetroManagerTests
