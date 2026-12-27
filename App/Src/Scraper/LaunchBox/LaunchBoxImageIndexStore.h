#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

#include "Error.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndex.h"
#include "Scraper/LaunchBox/LaunchBoxProgress.h"

namespace RetroManager
{

// Gives the LaunchBox image index of a folder: the one kept for the session, else the index file when it was made from these very files (same
// sizes and times of Metadata.xml and Files.xml, same format version), else a new build from the data, which is saved. The build also makes
// the name index of the list filter, which is handed to LaunchBoxIndexStore, so that one read of the 500 MB file serves both. Thread safe: a
// build holds the lock, a second caller waits and then gets the same index.
class LaunchBoxImageIndexStore
{
public:
    LaunchBoxImageIndexStore() = delete;

    enum class Source
    {
        Kept,
        Loaded,
        Built
    };
    struct Got
    {
        std::shared_ptr<const LaunchBoxImageIndex> index;
        Source source = Source::Kept;
        // Not empty when a built index could not be saved (the index is good for this session; the next one builds again).
        std::string saveProblem;
    };

    // An Error when the folder has no Metadata.xml, the data cannot be read, or the build is cancelled. `indexFile` is where the index is kept
    // (normally LaunchBoxFiles::IndexFile in the folder). progress and cancel may be null.
    [[nodiscard]] static std::expected<Got, GenericData::Error> Get(const std::filesystem::path& folder, const std::filesystem::path& indexFile,
                                                                    LaunchBoxProgress* progress, const std::atomic<bool>* cancel);
    // The index file of a folder.
    [[nodiscard]] static std::filesystem::path IndexFileOf(const std::filesystem::path& folder) { return folder / LaunchBoxFiles::IndexFile; }
    // Forgets the kept index (tests).
    static void Clear();

private:
    static inline std::mutex s_mutex;
    static inline std::shared_ptr<const LaunchBoxImageIndex> s_index;
    static inline std::filesystem::path s_folder;
    static inline std::filesystem::path s_indexFile;
};

} // namespace RetroManager
