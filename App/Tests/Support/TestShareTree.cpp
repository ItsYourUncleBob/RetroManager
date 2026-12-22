#include "Support/TestShareTree.h"

#include <format>
#include <fstream>
#include <stdexcept>

#include "Path.h"
#include "Support/TestBytes.h"

namespace RetroManagerTests
{

void TestShareTree::AddDirectory(std::string_view path)
{
    TestShareEntry entry;
    entry.path = std::string(path);
    entry.isDirectory = true;
    m_entries.push_back(std::move(entry));
}

void TestShareTree::AddFile(std::string_view path, std::vector<std::byte> bytes, TestExt4FileLayout layout)
{
    TestShareEntry entry;
    entry.path = std::string(path);
    entry.bytes = std::move(bytes);
    entry.layout = layout;
    m_entries.push_back(std::move(entry));
}

void TestShareTree::AddSymlink(std::string_view path, std::string_view target)
{
    TestShareEntry entry;
    entry.path = std::string(path);
    entry.isSymlink = true;
    entry.linkTarget = std::string(target);
    m_entries.push_back(std::move(entry));
}

const TestShareEntry* TestShareTree::Find(std::string_view path) const
{
    for (const TestShareEntry& entry : m_entries)
    {
        if (entry.path == path)
            return &entry;
    }
    return nullptr;
}

void TestShareTree::Append(const TestShareTree& other)
{
    m_entries.insert(m_entries.end(), other.m_entries.begin(), other.m_entries.end());
}

void TestShareTree::WriteTo(TestExt4Writer& writer) const
{
    for (const TestShareEntry& entry : m_entries)
    {
        if (entry.isDirectory)
            writer.AddDirectory(entry.path);
        else if (entry.isSymlink)
            writer.AddSymlink(entry.path, entry.linkTarget);
        else
            writer.AddFile(entry.path, entry.bytes, entry.layout);
    }
}

void TestShareTree::WriteToFolder(const std::filesystem::path& root, std::string_view stripPrefix) const
{
    std::filesystem::create_directories(root);
    for (const TestShareEntry& entry : m_entries)
    {
        if (entry.isSymlink || !entry.path.starts_with(stripPrefix))
            continue;
        const std::string relative = entry.path.substr(stripPrefix.size());
        if (relative.size() < 2)
            continue;
        const std::filesystem::path local = root / GenericData::Path::FromUtf8(relative.substr(1));
        if (entry.isDirectory)
        {
            std::filesystem::create_directories(local);
            continue;
        }
        std::filesystem::create_directories(local.parent_path());
        std::ofstream out(local, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::runtime_error("cannot write a test file");
        out.write(reinterpret_cast<const char*>(entry.bytes.data()), static_cast<std::streamsize>(entry.bytes.size()));
    }
}

TestShareTree TestShareTree::Games()
{
    TestShareTree tree;
    tree.AddFile("/roms/snes/Example Quest.sfc", TestBytes::FromText("Example Quest: made-up test data, not a game.\n"));
    tree.AddFile("/roms/snes/Caf\xC3\xA9 D\xC3\xA9j\xC3\xA0 Vu \xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0.sfc", TestBytes::Pattern(700, 3));
    tree.AddFile("/roms/snes/gamelist.xml",
                 TestBytes::FromText("<?xml version=\"1.0\"?>\n<gameList>\n  <game><path>./Example Quest.sfc</path><name>Example Quest</name></game>\n</gameList>\n"));
    tree.AddFile("/roms/snes/images/Example Quest-image.png", TestBytes::Pattern(1500, 4));
    tree.AddFile("/roms/nes/Sample Game.nes", TestBytes::Pattern(5000, 5));
    tree.AddFile("/roms/nes/Sample Game.zip", TestBytes::Pattern(300, 6));
    tree.AddFile("/roms/nes/media/Sample Game.txt", TestBytes::FromText("a note about the made-up game"));
    tree.AddDirectory("/roms/gba");
    tree.AddFile("/roms/empty.txt", {});
    return tree;
}

TestShareTree TestShareTree::Stress(std::uint32_t blockSize)
{
    TestShareTree tree;
    // More than one block group of 1 MB, so the data is split at a group boundary.
    tree.AddFile("/roms/big/Large File.bin", TestBytes::Pattern(1500000, 11));
    TestExt4FileLayout scattered;
    scattered.maxBlocksPerExtent = 1;
    scattered.gapBetweenExtents = true;
    tree.AddFile("/roms/fragmented/Scattered.bin", TestBytes::Pattern(40000, 12), scattered);
    tree.AddFile("/roms/fragmented/Three.bin", TestBytes::Pattern(3ull * blockSize - 17, 13), scattered);
    tree.AddFile("/roms/blocks/ExactBlock.bin", TestBytes::Pattern(blockSize, 14));
    tree.AddFile("/roms/blocks/OneOver.bin", TestBytes::Pattern(blockSize + 1ull, 15));
    tree.AddFile("/roms/blocks/Empty.bin", {});
    std::string deep = "/deep";
    for (char level = 'a'; level <= 'm'; ++level)
        deep += std::format("/Level {}", level);
    tree.AddFile(deep + "/Bottom.txt", TestBytes::FromText("the bottom of a deep folder"));
    for (int i = 0; i < 600; ++i)
        tree.AddFile(std::format("/many/Entry {:04}.txt", i), {});
    return tree;
}

TestShareTree TestShareTree::Links()
{
    TestShareTree tree;
    tree.AddSymlink("/links/fast", "../roms/snes/Example Quest.sfc");
    tree.AddSymlink("/links/absolute", "/roms/nes/Sample Game.nes");
    tree.AddSymlink("/links/mounted", "/userdata/roms/nes/Sample Game.nes");
    // A target of 60 bytes or more does not fit in the inode: stored in a block.
    std::string longTarget = "../roms/";
    for (int i = 0; i < 6; ++i)
        longTarget += "snes/../";
    longTarget += "snes/Example Quest.sfc";
    tree.AddSymlink("/links/block", longTarget);
    tree.AddSymlink("/links/directory", "../roms/snes");
    tree.AddSymlink("/links/dangling", "../roms/missing.sfc");
    tree.AddSymlink("/links/loopA", "loopB");
    tree.AddSymlink("/links/loopB", "loopA");
    tree.AddSymlink("/links/self", "self");
    // chain1 -> chain2 -> ... -> chain10 -> a file: chain3 is 8 links deep (followed), chain2 is 9 (too deep).
    for (int i = 1; i < 10; ++i)
        tree.AddSymlink(std::format("/links/chain{}", i), std::format("chain{}", i + 1));
    tree.AddSymlink("/links/chain10", "../roms/nes/Sample Game.nes");
    return tree;
}

TestShareTree TestShareTree::Everything(std::uint32_t blockSize)
{
    TestShareTree tree = Games();
    tree.Append(Stress(blockSize));
    tree.Append(Links());
    return tree;
}

} // namespace RetroManagerTests
