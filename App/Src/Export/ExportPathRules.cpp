#include "Export/ExportPathRules.h"

#include <cctype>

#include "Path.h"

namespace RetroManager
{

std::optional<std::string> ExportPathRules::CleanRelative(std::string_view text, bool backslashIsSeparator)
{
    if (text.empty())
        return std::nullopt;
    // "/x" and "\x" are absolute. (A game list may write "/x"; the import treats that as relative, so callers that read game lists strip
    // the leading separator first.)
    if (text.front() == '/' || text.front() == '\\')
        return std::nullopt;
    std::string result;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t end = start;
        while (end < text.size() && text[end] != '/' && !(backslashIsSeparator && text[end] == '\\'))
            ++end;
        const std::string_view part = text.substr(start, end - start);
        start = end + 1;
        if (part.empty() || part == ".")
            continue;
        if (part == "..")
            return std::nullopt;
        for (const char c : part)
        {
            const unsigned char u = static_cast<unsigned char>(c);
            if (u < 0x20 || u == 0x7f || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || c == '\\')
                return std::nullopt;
        }
        if (!result.empty())
            result += '/';
        result += part;
    }
    if (result.empty())
        return std::nullopt;
    const std::size_t firstEnd = result.find('/');
    const std::string_view first = std::string_view(result).substr(0, firstEnd);
    if (first == ManagedFolder)
        return std::nullopt;
    return result;
}

std::string ExportPathRules::Join(std::string_view directory, std::string_view name)
{
    if (directory.empty())
        return std::string(name);
    std::string result(directory);
    result += '/';
    result += name;
    return result;
}

std::string ExportPathRules::Parent(std::string_view path)
{
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string() : std::string(path.substr(0, slash));
}

std::string ExportPathRules::FileName(std::string_view path)
{
    const std::size_t slash = path.rfind('/');
    return std::string(slash == std::string_view::npos ? path : path.substr(slash + 1));
}

std::string ExportPathRules::SystemOf(std::string_view path)
{
    const std::optional<std::string> rest = RelativeTo(path, "roms");
    const std::size_t slash = rest ? rest->find('/') : std::string::npos;
    return slash == std::string::npos ? std::string() : rest->substr(0, slash);
}

std::optional<std::string> ExportPathRules::RelativeTo(std::string_view path, std::string_view directory)
{
    if (directory.empty())
        return std::string(path);
    if (path.size() <= directory.size() + 1 || path.compare(0, directory.size(), directory) != 0 || path[directory.size()] != '/')
        return std::nullopt;
    return std::string(path.substr(directory.size() + 1));
}

std::string ExportPathRules::CaseKey(std::string_view path)
{
    std::string key(path);
    for (char& c : key)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return key;
}

std::filesystem::path ExportPathRules::ToNative(const std::filesystem::path& root, std::string_view relative)
{
    return root / GenericData::Path::FromUtf8(relative);
}

} // namespace RetroManager
