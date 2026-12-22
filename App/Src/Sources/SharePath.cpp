#include "Sources/SharePath.h"

namespace RetroManager
{

std::vector<std::string> SharePath::Split(std::string_view path)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= path.size())
    {
        std::size_t end = path.find('/', start);
        if (end == std::string_view::npos)
            end = path.size();
        const std::string_view part = path.substr(start, end - start);
        if (part == "..")
        {
            if (!parts.empty())
                parts.pop_back();
        }
        else if (!part.empty() && part != ".")
        {
            parts.emplace_back(part);
        }
        start = end + 1;
    }
    return parts;
}

std::string SharePath::Clean(std::string_view path)
{
    std::string result;
    for (const std::string& part : Split(path))
    {
        result += '/';
        result += part;
    }
    return result.empty() ? std::string("/") : result;
}

std::string SharePath::Join(std::string_view directory, std::string_view name)
{
    std::string combined(directory);
    combined += '/';
    combined += name;
    return Clean(combined);
}

std::string SharePath::Parent(std::string_view path)
{
    std::vector<std::string> parts = Split(path);
    if (!parts.empty())
        parts.pop_back();
    std::string result;
    for (const std::string& part : parts)
    {
        result += '/';
        result += part;
    }
    return result.empty() ? std::string("/") : result;
}

std::string SharePath::FileName(std::string_view path)
{
    const std::vector<std::string> parts = Split(path);
    return parts.empty() ? std::string() : parts.back();
}

} // namespace RetroManager
