#include "Scraper/Cache/CacheFileIo.h"

#include <cstdio>
#include <format>
#include <random>
#include <system_error>

#include <io.h>

namespace RetroManager
{

using GenericData::Error;

namespace fs = std::filesystem;

namespace
{

Error FileError(std::string_view what, const fs::path& path, std::string_view reason)
{
    return Error(std::format("{} '{}': {}", what, path.generic_string(), reason), path);
}

std::string RandomSuffix()
{
    std::random_device device;
    std::uniform_int_distribution<std::uint32_t> distribution;
    return std::format("{:08x}{:08x}", distribution(device), distribution(device));
}

} // namespace

std::expected<std::string, Error> CacheFileIo::ReadAll(const fs::path& path)
{
    std::FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || file == nullptr)
        return std::unexpected(FileError("Cannot open", path, "the file cannot be opened for reading"));
    std::string bytes;
    char buffer[1 << 16];
    for (;;)
    {
        const std::size_t got = std::fread(buffer, 1, sizeof(buffer), file);
        bytes.append(buffer, got);
        if (got < sizeof(buffer))
            break;
    }
    const bool failed = std::ferror(file) != 0;
    std::fclose(file);
    if (failed)
        return std::unexpected(FileError("Cannot read", path, "a read error occurred"));
    return bytes;
}

std::expected<void, Error> CacheFileIo::WriteAtomic(const fs::path& path, std::string_view bytes)
{
    std::error_code code;
    const fs::path folder = path.parent_path();
    if (!folder.empty())
    {
        fs::create_directories(folder, code);
        if (code)
            return std::unexpected(FileError("Cannot create the folder of", path, code.message()));
    }

    fs::path temporary = path;
    temporary += ".tmp-" + RandomSuffix();

    std::FILE* file = nullptr;
    if (_wfopen_s(&file, temporary.c_str(), L"wb") != 0 || file == nullptr)
        return std::unexpected(FileError("Cannot create", temporary, "the temporary file cannot be opened for writing"));
    bool ok = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    ok = ok && std::fflush(file) == 0;
    ok = ok && _commit(_fileno(file)) == 0;
    ok = (std::fclose(file) == 0) && ok;
    if (!ok)
    {
        fs::remove(temporary, code);
        return std::unexpected(FileError("Cannot write", temporary, "the data could not be written and flushed"));
    }

    fs::rename(temporary, path, code);
    if (code)
    {
        const std::string reason = code.message();
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return std::unexpected(FileError("Cannot replace", path, reason));
    }
    return {};
}

} // namespace RetroManager
