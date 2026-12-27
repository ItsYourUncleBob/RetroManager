#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>

#include "Error.h"
#include "GameNames/LaunchBoxNameIndex.h"

namespace RetroManager
{

// Keeps the LaunchBox index of the last folder used for the rest of the session, so that filtering the second system does not read
// Metadata.xml again (Docs/Design/Curation.md has the measured build time). There is no index file on disk: the 500 MB file is read in a few
// seconds, and nothing is written next to it. The index is replaced when the folder, or the size or time of Metadata.xml or Files.xml, differ.
// Thread safe (a build holds the lock: a second caller waits for it and then gets the same index).
class LaunchBoxIndexStore
{
public:
    LaunchBoxIndexStore() = delete;

    // The index of the folder: the kept one when it is current, else a new build (LaunchBoxIndexBuilder::Build).
    [[nodiscard]] static std::expected<std::shared_ptr<const LaunchBoxNameIndex>, GenericData::Error> Get(const std::filesystem::path& folder,
                                                                                                     const std::atomic<bool>* cancel,
                                                                                                     bool* built = nullptr);
    // Keeps an index somebody else built from this folder (the scraper's index build makes both in one pass): the next Get finds it while the
    // size and time of the files are those now. The caller makes sure the files did not change during the build.
    static void Offer(const std::filesystem::path& folder, std::shared_ptr<const LaunchBoxNameIndex> index);
    // Forgets the kept index (tests).
    static void Clear();

private:
    struct Stamp
    {
        std::filesystem::path folder;
        std::uintmax_t metadataSize = 0;
        std::filesystem::file_time_type metadataTime;
        std::uintmax_t filesSize = 0;
        std::filesystem::file_time_type filesTime;
        bool operator==(const Stamp&) const = default;
    };
    static Stamp StampOf(const std::filesystem::path& folder);

    static inline std::mutex s_mutex;
    static inline std::shared_ptr<const LaunchBoxNameIndex> s_index;
    static inline Stamp s_stamp;
};

} // namespace RetroManager
