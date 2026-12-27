#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>

namespace RetroManager
{

// Where LaunchBox data lives and what it is called: the folder of the scrape cache, the files of the dump, the two addresses. Facts only;
// Docs/Design/LaunchBox.md has the story.
class LaunchBoxFiles
{
public:
    LaunchBoxFiles() = delete;

    // The folder under a scrape cache root.
    static constexpr const char* FolderName = "LaunchBox";
    // The files unpacked from the dump. Metadata.xml is required; the other two are used when present (Mame.xml is unpacked as the old tool
    // did, but nothing reads it).
    static constexpr const char* MetadataFile = "Metadata.xml";
    static constexpr const char* MameFile = "Mame.xml";
    static constexpr const char* FilesFile = "Files.xml";
    // The index of this program, beside the data. A different name from the files of the old tool (lbindex.dat) and of the old name index.
    static constexpr const char* IndexFile = "LaunchBoxImages.rmidx";
    // The dump, and where the images are.
    static constexpr const char* DumpUrl = "https://gamesdb.launchbox-app.com/Metadata.zip";
    static constexpr const char* ImageBaseUrl = "https://images.launchbox-app.com/";
    // What the program calls itself to the servers (no personal details).
    static constexpr const char* UserAgent = "RetroManager";

    // The LaunchBox folder of a scrape cache root.
    [[nodiscard]] static std::filesystem::path FolderOf(const std::filesystem::path& cacheRoot) { return cacheRoot / FolderName; }

    // The size and time of the files an index is built from; two equal stamps mean the same data.
    struct Stamp
    {
        std::uint64_t metadataSize = 0;
        std::int64_t metadataTime = 0;
        std::uint64_t filesSize = 0;
        std::int64_t filesTime = 0;
        bool operator==(const Stamp&) const = default;
    };
    [[nodiscard]] static Stamp StampOf(const std::filesystem::path& folder);

    // Whether the folder holds a set to work with, and when it was made.
    struct Status
    {
        // Metadata.xml exists and is not empty.
        bool usable = false;
        std::uint64_t metadataSize = 0;
        // The time of Metadata.xml (when it was unpacked).
        std::chrono::system_clock::time_point date;
    };
    [[nodiscard]] static Status StatusOf(const std::filesystem::path& folder);
};

} // namespace RetroManager
