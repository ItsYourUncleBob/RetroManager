#pragma once

#include <filesystem>
#include <mutex>
#include <unordered_map>

namespace RetroManager
{

// Does a media file exist. Either asks the file system every time, or (cached) remembers the answer until Clear(): checking the files of
// thousands of games on every change would block, so the missing-media index asks once per file and forgets only when told to (Rebuild).
// A cached answer can be out of date after a file is created or deleted outside the program: Clear() it (the index's Rebuild does).
// Thread safe.
class MediaFileCheck
{
public:
    explicit MediaFileCheck(bool cached = false) : m_cached(cached) {}

    [[nodiscard]] bool Exists(const std::filesystem::path& file);
    void Clear();
    [[nodiscard]] bool IsCached() const { return m_cached; }
    // How many answers are remembered, and how many times the file system was asked (for tests and measurements).
    [[nodiscard]] std::size_t Remembered() const;
    [[nodiscard]] std::size_t Asked() const;

private:
    bool m_cached = false;
    mutable std::mutex m_mutex;
    std::unordered_map<std::string, bool> m_known;
    std::size_t m_asked = 0;
};

} // namespace RetroManager
