#include "ImageTool/GlobPattern.h"

#include <string>
#include <vector>

namespace RetroManager
{

namespace
{

std::vector<std::string_view> SplitParts(std::string_view text)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= text.size(); ++i)
    {
        if (i == text.size() || text[i] == '/' || text[i] == '\\')
        {
            if (i > start)
                parts.push_back(text.substr(start, i - start));
            start = i + 1;
        }
    }
    return parts;
}

char Lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

// One part against one pattern part: '*' and '?', no backtracking beyond the last star (linear in practice).
bool PartMatches(std::string_view pattern, std::string_view text)
{
    std::size_t p = 0;
    std::size_t t = 0;
    std::size_t starPattern = std::string_view::npos;
    std::size_t starText = 0;
    while (t < text.size())
    {
        if (p < pattern.size() && pattern[p] == '*')
        {
            starPattern = p++;
            starText = t;
        }
        else if (p < pattern.size() && (pattern[p] == '?' || Lower(pattern[p]) == Lower(text[t])))
        {
            ++p;
            ++t;
        }
        else if (starPattern != std::string_view::npos)
        {
            p = starPattern + 1;
            t = ++starText;
        }
        else
            return false;
    }
    while (p < pattern.size() && pattern[p] == '*')
        ++p;
    return p == pattern.size();
}

bool PartsMatch(const std::vector<std::string_view>& pattern, std::size_t p, const std::vector<std::string_view>& path, std::size_t t)
{
    while (p < pattern.size())
    {
        if (pattern[p] == "**")
        {
            while (p < pattern.size() && pattern[p] == "**")
                ++p;
            if (p == pattern.size())
                return true;
            for (std::size_t skip = t; skip <= path.size(); ++skip)
            {
                if (PartsMatch(pattern, p, path, skip))
                    return true;
            }
            return false;
        }
        if (t >= path.size() || !PartMatches(pattern[p], path[t]))
            return false;
        ++p;
        ++t;
    }
    return t == path.size();
}

} // namespace

bool GlobPattern::Matches(std::string_view pattern, std::string_view path)
{
    return PartsMatch(SplitParts(pattern), 0, SplitParts(path), 0);
}

} // namespace RetroManager
