#include "Export/ExportFolderView.h"

#include <format>
#include <system_error>

#include "Export/ExportFileTimes.h"
#include "Export/ExportPathRules.h"
#include "FileUtil.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Error;

namespace fs = std::filesystem;

ExportDestinationFile ExportFolderView::Stat(const fs::path& path)
{
    ExportDestinationFile result;
    std::error_code ec;
    const fs::file_status status = fs::status(path, ec);
    if (ec || status.type() == fs::file_type::not_found)
        return result;
    result.exists = true;
    if (status.type() == fs::file_type::directory)
    {
        result.isDirectory = true;
        return result;
    }
    const std::uintmax_t size = fs::file_size(path, ec);
    result.size = ec ? 0 : size;
    result.time = ExportFileTimes::Of(path).value_or(0);
    return result;
}

std::expected<void, Error> ExportFolderView::Preload(const std::vector<std::string>& systemFolders, const std::atomic<bool>* cancel)
{
    std::string firstError;
    for (const std::string& folder : systemFolders)
    {
        if (cancel != nullptr && cancel->load())
            return std::unexpected(Error("reading the destination was cancelled"));
        const std::string relative = "roms/" + folder;
        const fs::path directory = ExportPathRules::ToNative(m_root, relative);
        std::error_code ec;
        if (!fs::is_directory(directory, ec))
        {
            // Nothing there: everything below is missing.
            m_listedPrefixes.push_back(relative + "/");
            continue;
        }
        std::unordered_map<std::string, ExportDestinationFile> found;
        fs::recursive_directory_iterator it(directory, fs::directory_options::skip_permission_denied, ec);
        const fs::recursive_directory_iterator end;
        bool complete = !ec;
        while (!ec && it != end)
        {
            const fs::directory_entry& entry = *it;
            ExportDestinationFile file;
            file.exists = true;
            std::error_code entryError;
            const fs::file_status status = entry.status(entryError);
            if (!entryError)
            {
                if (status.type() == fs::file_type::directory)
                {
                    file.isDirectory = true;
                }
                else
                {
                    file.size = entry.file_size(entryError);
                    if (entryError)
                        file.size = 0;
                    file.time = ExportFileTimes::FromFileTime(entry.last_write_time(entryError));
                }
                found.emplace(GenericData::Path::ToUtf8(entry.path().lexically_relative(m_root)), file);
            }
            it.increment(ec);
        }
        if (ec)
            complete = false;
        if (!complete)
        {
            if (firstError.empty())
                firstError = std::format("the destination folder '{}' could not be listed completely: {}", GenericData::Path::ToNativeUtf8(directory), ec.message());
            continue;
        }
        m_files.merge(found);
        m_listedPrefixes.push_back(relative + "/");
    }
    if (!firstError.empty())
        return std::unexpected(Error(firstError));
    return {};
}

const std::string* ExportFolderView::PreloadedPrefixOf(std::string_view path) const
{
    for (const std::string& prefix : m_listedPrefixes)
    {
        if (path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0)
            return &prefix;
    }
    return nullptr;
}

ExportDestinationFile ExportFolderView::Find(std::string_view path) const
{
    if (PreloadedPrefixOf(path) != nullptr)
    {
        const auto it = m_files.find(std::string(path));
        return it == m_files.end() ? ExportDestinationFile{} : it->second;
    }
    return Stat(ExportPathRules::ToNative(m_root, path));
}

std::expected<std::optional<std::string>, Error> ExportFolderView::ReadText(std::string_view path) const
{
    const fs::path file = ExportPathRules::ToNative(m_root, path);
    std::error_code ec;
    const fs::file_status status = fs::status(file, ec);
    if (ec || status.type() == fs::file_type::not_found)
        return std::optional<std::string>();
    if (status.type() != fs::file_type::regular)
        return std::unexpected(Error("it exists and is not a file", file));
    std::expected<std::string, Error> text = GenericData::FileUtil::ReadTextFile(file);
    if (!text)
        return std::unexpected(text.error());
    return std::optional<std::string>(std::move(*text));
}

} // namespace RetroManager
