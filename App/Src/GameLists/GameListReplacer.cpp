#include "GameLists/GameListReplacer.h"

#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>

#include "FileUtil.h"
#include "Path.h"

namespace RetroManager
{

namespace fs = std::filesystem;
using GenericData::Error;

std::optional<std::string> GameListReplacer::ReadBytes(const fs::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
        return std::nullopt;
    std::string bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    if (stream.bad())
        return std::nullopt;
    return bytes;
}

std::expected<void, Error> GameListReplacer::CheckClear(const fs::path& list)
{
    std::error_code code;
    if (fs::is_symlink(list, code))
        return std::unexpected(Error("gamelist.xml is a link; it is left alone"));
    fs::path temporary = list;
    temporary += ".tmp";
    if (fs::exists(fs::symlink_status(temporary, code)))
        return std::unexpected(Error("gamelist.xml.tmp is in the way; gamelist.xml is left alone"));
    return {};
}

std::expected<std::string, Error> GameListReplacer::Replace(const fs::path& list, std::string_view expected, std::string_view replacement,
                                                            std::string_view stamp)
{
    if (const std::expected<void, Error> clear = CheckClear(list); !clear)
        return std::unexpected(clear.error());
    const std::optional<std::string> current = ReadBytes(list);
    if (!current || *current != expected)
        return std::unexpected(Error("gamelist.xml changed or cannot be read; it is left alone"));
    std::error_code code;
    fs::path backup;
    for (int number = 1;; ++number)
    {
        backup = list;
        backup += GenericData::Path::FromUtf8(number == 1 ? std::format(".{}.bak", stamp) : std::format(".{}-{}.bak", stamp, number));
        if (fs::exists(fs::symlink_status(backup, code)))
            continue;
        // copy_options::none never writes over a file.
        if (!fs::copy_file(list, backup, fs::copy_options::none, code))
            return std::unexpected(Error("the backup cannot be made (" + code.message() + "); gamelist.xml is left alone"));
        break;
    }
    const std::string backupName = GenericData::Path::ToUtf8(backup.filename());
    const std::optional<std::string> copy = ReadBytes(backup);
    if (!copy || *copy != expected)
        return std::unexpected(Error(std::format("the backup {} is not the old list; gamelist.xml is left alone", backupName)));

    if (std::expected<void, Error> written = GenericData::FileUtil::WriteTextFileAtomic(list, replacement); !written)
        return std::unexpected(written.error().WithContext(std::format("gamelist.xml was not replaced (the backup {} stays)", backupName)));
    return backupName;
}

std::expected<void, Error> GameListReplacer::Create(const fs::path& list, std::string_view bytes)
{
    std::FILE* file = nullptr;
    // "x": fails when the file is there.
    if (_wfopen_s(&file, list.c_str(), L"wbx") != 0 || file == nullptr)
        return std::unexpected(Error("gamelist.xml cannot be created"));
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
    const bool closed = std::fclose(file) == 0;
    if (!written || !closed)
    {
        std::error_code code;
        fs::remove(list, code);
        return std::unexpected(Error("gamelist.xml cannot be written"));
    }
    return {};
}

} // namespace RetroManager
