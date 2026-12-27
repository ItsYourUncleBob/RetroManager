#include "Scraper/Media/MediaFileCheck.h"

namespace RetroManager
{

bool MediaFileCheck::Exists(const std::filesystem::path& file)
{
    if (file.empty())
        return false;
    const std::string key = file.generic_string();
    if (m_cached)
    {
        const std::scoped_lock lock(m_mutex);
        if (const auto found = m_known.find(key); found != m_known.end())
            return found->second;
    }
    std::error_code ec;
    const bool exists = std::filesystem::is_regular_file(file, ec);
    const std::scoped_lock lock(m_mutex);
    ++m_asked;
    if (m_cached)
        m_known[key] = exists;
    return exists;
}

void MediaFileCheck::Clear()
{
    const std::scoped_lock lock(m_mutex);
    m_known.clear();
}

std::size_t MediaFileCheck::Remembered() const
{
    const std::scoped_lock lock(m_mutex);
    return m_known.size();
}

std::size_t MediaFileCheck::Asked() const
{
    const std::scoped_lock lock(m_mutex);
    return m_asked;
}

} // namespace RetroManager
