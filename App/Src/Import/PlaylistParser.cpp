#include "Import/PlaylistParser.h"

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

std::vector<std::string> PlaylistParser::ParseM3u(std::string_view text)
{
    // A byte order mark may precede the first line.
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    std::vector<std::string> result;
    for (std::string_view line : StringUtil::Split(text, '\n'))
    {
        line = StringUtil::Trim(line);
        if (line.empty() || line.front() == '#')
            continue;
        std::string name(line);
        for (char& c : name)
        {
            if (c == '\\')
                c = '/';
        }
        result.push_back(std::move(name));
    }
    return result;
}

std::vector<std::string> PlaylistParser::ParseCue(std::string_view text)
{
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    std::vector<std::string> result;
    for (std::string_view line : StringUtil::Split(text, '\n'))
    {
        line = StringUtil::Trim(line);
        if (line.size() < 6 || !StringUtil::EqualsIgnoreCase(line.substr(0, 4), "FILE") || (line[4] != ' ' && line[4] != '\t'))
            continue;
        std::string_view rest = StringUtil::Trim(line.substr(5));
        std::string_view name;
        if (!rest.empty() && rest.front() == '"')
        {
            const std::size_t close = rest.find('"', 1);
            name = close == std::string_view::npos ? rest.substr(1) : rest.substr(1, close - 1);
        }
        else
        {
            // Unquoted: up to the last space (the file type follows: BINARY, WAVE ...).
            const std::size_t space = rest.find_last_of(" \t");
            name = space == std::string_view::npos ? rest : rest.substr(0, space);
        }
        name = StringUtil::Trim(name);
        if (!name.empty())
            result.emplace_back(name);
    }
    return result;
}

std::vector<std::string> PlaylistParser::ParseGdi(std::string_view text)
{
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    std::vector<std::string> result;
    bool first = true;
    for (std::string_view line : StringUtil::Split(text, '\n'))
    {
        line = StringUtil::Trim(line);
        if (line.empty())
            continue;
        if (first)
        {
            first = false;
            continue;
        }
        // Four numbers, then the file name.
        std::size_t position = 0;
        for (int field = 0; field < 4 && position != std::string_view::npos; ++field)
        {
            position = line.find_first_of(" \t", position);
            if (position != std::string_view::npos)
                position = line.find_first_not_of(" \t", position);
        }
        if (position == std::string_view::npos)
            continue;
        std::string_view rest = line.substr(position);
        std::string_view name;
        if (rest.front() == '"')
        {
            const std::size_t close = rest.find('"', 1);
            name = close == std::string_view::npos ? rest.substr(1) : rest.substr(1, close - 1);
        }
        else
        {
            const std::size_t space = rest.find_first_of(" \t");
            name = space == std::string_view::npos ? rest : rest.substr(0, space);
        }
        name = StringUtil::Trim(name);
        if (!name.empty())
            result.emplace_back(name);
    }
    return result;
}

} // namespace RetroManager
