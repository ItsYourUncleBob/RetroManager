#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Support/TestExt4Writer.h"

namespace RetroManagerTests
{

struct TestShareEntry
{
    // Share path: "/roms/snes/Example Quest.sfc".
    std::string path;
    bool isDirectory = false;
    bool isSymlink = false;
    std::vector<std::byte> bytes;
    std::string linkTarget;
    TestExt4FileLayout layout;
};

// A made-up tree of share files (invented names, invented content, never a real ROM or media file) that can be put into a test ext4
// image or into a folder, so that the same answers can be expected from both.
class TestShareTree
{
public:
    void AddDirectory(std::string_view path);
    void AddFile(std::string_view path, std::vector<std::byte> bytes, TestExt4FileLayout layout = {});
    void AddSymlink(std::string_view path, std::string_view target);

    const std::vector<TestShareEntry>& Entries() const { return m_entries; }
    // The entry with this path, or null.
    const TestShareEntry* Find(std::string_view path) const;

    // Everything, links included.
    void WriteTo(TestExt4Writer& writer) const;
    // Adds the entries of another tree.
    void Append(const TestShareTree& other);
    // Directories and files into a folder (created if needed); symbolic links are not written (they need privileges on Windows).
    // With `stripPrefix` ("/roms") only the entries below it are written, without it: the layout "<root>/<system>".
    void WriteToFolder(const std::filesystem::path& root, std::string_view stripPrefix = {}) const;

    // Two systems with a few games, a game list, media and a name with accents and Japanese characters. Files and folders only.
    static TestShareTree Games();
    // For a block size: a file larger than one block group, a file in many extents (more than four, so the extent tree has a leaf
    // block), one in three extents, files of exactly one block and one block plus a byte, an empty file, a folder 14 levels deep and
    // a folder with 600 entries. Files and folders only.
    static TestShareTree Stress(std::uint32_t blockSize);
    // Symbolic links of every kind (see the tests) over the files of Games().
    static TestShareTree Links();
    // The three together.
    static TestShareTree Everything(std::uint32_t blockSize);

private:

    std::vector<TestShareEntry> m_entries;
};

} // namespace RetroManagerTests
