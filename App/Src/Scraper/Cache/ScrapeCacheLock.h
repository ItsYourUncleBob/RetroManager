#pragma once

#include <expected>
#include <filesystem>
#include <utility>

#include "Error.h"

namespace RetroManager
{

// Keeps two RetroManager processes from writing the same scrape cache. The lock is the file `<cacheRoot>/.retromanager.lock`, opened with
// no sharing and delete-on-close for as long as the object lives: a second open fails with a sharing violation while the first process runs,
// and the file goes away when the first process ends, also when it crashes (a file that is left behind anyway is not held by anyone and is
// simply opened again).
//
// The old RetroScraper does not know this lock. It can still write the same cache at the same time; do not run both on one cache.
class ScrapeCacheLock
{
public:
    // Takes the lock (the cache folder is created when missing). The error says that the cache is in use, and by which process when that can be
    // read.
    [[nodiscard]] static std::expected<ScrapeCacheLock, GenericData::Error> Acquire(const std::filesystem::path& cacheRoot);

    ScrapeCacheLock(ScrapeCacheLock&& other) noexcept;
    ScrapeCacheLock& operator=(ScrapeCacheLock&& other) noexcept;
    ScrapeCacheLock(const ScrapeCacheLock&) = delete;
    ScrapeCacheLock& operator=(const ScrapeCacheLock&) = delete;
    ~ScrapeCacheLock();

    const std::filesystem::path& Path() const { return m_path; }

private:
    ScrapeCacheLock(void* handle, std::filesystem::path path) : m_handle(handle), m_path(std::move(path)) {}
    void Release();

    void* m_handle = nullptr;
    std::filesystem::path m_path;
};

} // namespace RetroManager
