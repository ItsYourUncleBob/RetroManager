#include "Identify/DatFileFinder.h"

#include <algorithm>
#include <format>
#include <set>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;
namespace fs = std::filesystem;

namespace
{

bool IsSkippedFolder(const std::string& name)
{
    const std::string lower = StringUtil::ToLowerAscii(name);
    return lower == "rdb" || lower == "cht" || lower == "cursors" || lower == "scripts" || (!lower.empty() && lower[0] == '.');
}

std::string KeyOf(const fs::path& path)
{
    return StringUtil::ToLowerAscii(path.lexically_normal().generic_string());
}

// Collects the files below `folder` that have one of the extensions (lower case, with the dot).
void Walk(const fs::path& folder, const std::set<std::string>& extensions, bool skipFolders, const std::atomic<bool>* cancel, std::vector<fs::path>& found, std::vector<std::string>& problems)
{
    std::error_code ec;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
    if (ec)
    {
        problems.push_back(std::format("'{}' cannot be listed: {}", folder.generic_string(), ec.message()));
        return;
    }
    for (const fs::recursive_directory_iterator end; it != end; it.increment(ec))
    {
        if (ec)
        {
            problems.push_back(std::format("'{}' cannot be listed completely: {}", folder.generic_string(), ec.message()));
            return;
        }
        if (cancel != nullptr && cancel->load())
            return;
        std::error_code statusError;
        if (it->is_directory(statusError))
        {
            if (skipFolders && IsSkippedFolder(it->path().filename().string()))
                it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(statusError))
            continue;
        if (extensions.contains(StringUtil::ToLowerAscii(it->path().extension().string())))
            found.push_back(it->path());
    }
}

// Order: the path without regard to case, then as written.
struct ByPath
{
    bool operator()(const fs::path& a, const fs::path& b) const
    {
        const std::string ka = KeyOf(a);
        const std::string kb = KeyOf(b);
        return ka != kb ? ka < kb : a.generic_string() < b.generic_string();
    }
};

fs::path Resolve(const std::string& text, const fs::path& projectFolder)
{
    const fs::path path = fs::path(std::u8string(text.begin(), text.end()));
    return path.is_absolute() ? path : projectFolder / path;
}

// Adds the files of one group, sorted; a file already listed stays where it is.
void AddGroup(std::vector<fs::path> files, int group, std::set<std::string>& seen, DatFileList& list)
{
    std::ranges::sort(files, ByPath());
    for (fs::path& file : files)
    {
        if (seen.insert(KeyOf(file)).second)
            list.files.push_back(DatFileRef{std::move(file), group});
    }
}

} // namespace

DatFileList DatFileFinder::Find(const std::vector<std::string>& datPaths, const std::string& libretroPath, const fs::path& projectFolder, const std::atomic<bool>* cancel)
{
    DatFileList list;
    std::set<std::string> seen;
    std::vector<fs::path> user;
    for (const std::string& text : datPaths)
    {
        const fs::path path = Resolve(text, projectFolder);
        std::error_code ec;
        if (fs::is_directory(path, ec))
            Walk(path, {".dat", ".xml"}, false, cancel, user, list.problems);
        else if (fs::is_regular_file(path, ec))
            user.push_back(path);
        else
            list.problems.push_back(std::format("'{}' does not exist", path.generic_string()));
    }
    AddGroup(std::move(user), 0, seen, list);

    if (!libretroPath.empty())
    {
        const fs::path path = Resolve(libretroPath, projectFolder);
        std::error_code ec;
        std::vector<fs::path> libretro;
        if (fs::is_directory(path, ec))
            Walk(path, {".dat"}, true, cancel, libretro, list.problems);
        else
            list.problems.push_back(std::format("the libretro database folder '{}' does not exist", path.generic_string()));
        AddGroup(std::move(libretro), 1, seen, list);
    }
    return list;
}

} // namespace RetroManager
