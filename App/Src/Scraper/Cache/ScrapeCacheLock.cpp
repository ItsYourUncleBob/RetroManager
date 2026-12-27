#include "Scraper/Cache/ScrapeCacheLock.h"

#include <format>
#include <string>
#include <system_error>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace RetroManager
{

using GenericData::Error;

namespace fs = std::filesystem;

namespace
{

// The process id the holder wrote into the file, or an empty string when it cannot be read.
std::string HolderText(const fs::path& path)
{
    HANDLE reader = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (reader == INVALID_HANDLE_VALUE)
        return {};
    char buffer[64] = {};
    DWORD got = 0;
    ReadFile(reader, buffer, sizeof(buffer) - 1, &got, nullptr);
    CloseHandle(reader);
    return std::string(buffer, got);
}

} // namespace

std::expected<ScrapeCacheLock, Error> ScrapeCacheLock::Acquire(const fs::path& cacheRoot)
{
    std::error_code code;
    fs::create_directories(cacheRoot, code);
    if (code)
        return std::unexpected(Error(std::format("Cannot create the cache folder '{}': {}", cacheRoot.generic_string(), code.message())));

    const fs::path path = cacheRoot / ".retromanager.lock";
    // Others may read the file (to name the holder) but not write it, and nobody else may open it with write access while it is held.
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        const DWORD lastError = GetLastError();
        if (lastError == ERROR_SHARING_VIOLATION || lastError == ERROR_LOCK_VIOLATION || lastError == ERROR_ACCESS_DENIED)
        {
            const std::string holder = HolderText(path);
            return std::unexpected(Error(std::format("The scrape cache '{}' is in use by another RetroManager process{}.", cacheRoot.generic_string(),
                                                     holder.empty() ? std::string() : " (process id " + holder + ")"),
                                         path));
        }
        return std::unexpected(Error(std::format("Cannot create the lock file '{}' (Windows error {}).", path.generic_string(), lastError), path));
    }

    // Text of the holder's process id (the file may hold older text from a crash: it is overwritten from the start and cut to length).
    const std::string text = std::to_string(GetCurrentProcessId());
    DWORD written = 0;
    SetFilePointer(handle, 0, nullptr, FILE_BEGIN);
    WriteFile(handle, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    SetEndOfFile(handle);
    FlushFileBuffers(handle);
    return ScrapeCacheLock(handle, path);
}

ScrapeCacheLock::ScrapeCacheLock(ScrapeCacheLock&& other) noexcept : m_handle(std::exchange(other.m_handle, nullptr)), m_path(std::move(other.m_path))
{
}

ScrapeCacheLock& ScrapeCacheLock::operator=(ScrapeCacheLock&& other) noexcept
{
    if (this != &other)
    {
        Release();
        m_handle = std::exchange(other.m_handle, nullptr);
        m_path = std::move(other.m_path);
    }
    return *this;
}

ScrapeCacheLock::~ScrapeCacheLock()
{
    Release();
}

void ScrapeCacheLock::Release()
{
    if (m_handle != nullptr)
    {
        CloseHandle(m_handle);
        m_handle = nullptr;
    }
}

} // namespace RetroManager
