#include "Export/ExportDestinationCheck.h"

#include <format>
#include <system_error>

#include "Data/Destinations/Destination.h"
#include "Import/ImportSnapshotBuilder.h"
#include "Path.h"

namespace RetroManager
{

namespace
{

std::string Key(const std::filesystem::path& path)
{
    std::error_code ec;
    std::filesystem::path resolved = std::filesystem::weakly_canonical(path, ec);
    if (ec)
        resolved = path.lexically_normal();
    std::string text = resolved.generic_string();
    while (text.size() > 1 && text.back() == '/')
        text.pop_back();
#ifdef _WIN32
    for (char& c : text)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
#endif
    return text;
}

} // namespace

bool ExportDestinationCheck::IsSameOrInside(const std::filesystem::path& inner, const std::filesystem::path& outer)
{
    const std::string a = Key(inner);
    const std::string b = Key(outer);
    if (a == b)
        return true;
    const std::string prefix = b.back() == '/' ? b : b + "/";
    return a.starts_with(prefix);
}

std::optional<std::string> ExportDestinationCheck::Problem(const GenericData::GDDocument& document, const GenericData::UniqueId& destination)
{
    const auto* item = dynamic_cast<const Destination*>(document.Find(destination));
    if (item == nullptr)
        return "The destination is not in the project any more.";
    return Problem(item->Name(), item->RootPath(), document.Path().parent_path(), ImportSnapshotBuilder::SourcesOf(document));
}

std::optional<std::string> ExportDestinationCheck::Problem(std::string_view destinationName, std::string_view rootPath, const std::filesystem::path& projectFolder,
                                                           const std::vector<ImportSourceInfo>& sources)
{
    if (rootPath.empty())
        return std::format("The destination '{}' has no folder set (RootPath).", destinationName);
    std::filesystem::path root = GenericData::Path::FromUtf8(std::string(rootPath));
    if (root.is_relative() && !projectFolder.empty())
        root = projectFolder / root;
    root = root.lexically_normal();
    std::error_code ec;
    const bool exists = std::filesystem::exists(root, ec);
    if (ec || !exists)
    {
        return std::format("The folder '{}' of the destination '{}' does not exist. Is the device or share connected? The export never creates it.", root.generic_string(),
                           destinationName);
    }
    if (!std::filesystem::is_directory(root, ec))
        return std::format("The path '{}' of the destination '{}' is not a folder.", root.generic_string(), destinationName);
    if (!projectFolder.empty() && IsSameOrInside(root, projectFolder) && IsSameOrInside(projectFolder, root))
        return std::format("The folder of the destination '{}' is the project folder; an export would write into it.", destinationName);
    for (const ImportSourceInfo& source : sources)
    {
        if (source.isImage || source.location.empty())
            continue;
        if (IsSameOrInside(root, source.location))
        {
            return std::format("The folder '{}' of the destination '{}' is the folder of the source '{}' or inside it; an export would write into a source.", root.generic_string(),
                               destinationName, source.name);
        }
        if (IsSameOrInside(source.location, root))
        {
            return std::format("The folder '{}' of the destination '{}' contains the source '{}' ('{}'); a destination must be a folder of its own.", root.generic_string(),
                               destinationName, source.name, source.location.generic_string());
        }
    }
    return std::nullopt;
}

} // namespace RetroManager
