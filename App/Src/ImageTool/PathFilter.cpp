#include "ImageTool/PathFilter.h"

#include "ImageTool/GlobPattern.h"

namespace RetroManager
{

bool PathFilter::IsExcluded(std::string_view relativePath) const
{
    for (const std::string& pattern : m_exclude)
    {
        if (GlobPattern::Matches(pattern, relativePath))
            return true;
    }
    return false;
}

bool PathFilter::IsWanted(std::string_view relativePath) const
{
    if (IsExcluded(relativePath))
        return false;
    if (m_include.empty())
        return true;
    for (const std::string& pattern : m_include)
    {
        if (GlobPattern::Matches(pattern, relativePath))
            return true;
    }
    return false;
}

} // namespace RetroManager
