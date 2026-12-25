#include "Identify/IdentifyHits.h"

namespace RetroManager
{

namespace
{

// True when `a` wins over `b`: the lower file index (the files are numbered in the order they win in); the same file keeps the earlier entry.
bool Beats(const IdentifyHit& a, const IdentifyHit& b)
{
    return a.fileIndex < b.fileIndex;
}

} // namespace

void IdentifyHits::Put(Single& map, IdentifyHit hit)
{
    auto found = map.find(hit.key);
    if (found == map.end())
    {
        const std::string key = hit.key;
        map.emplace(key, std::move(hit));
    }
    else if (Beats(hit, found->second))
        found->second = std::move(hit);
}

void IdentifyHits::Add(IdentifyHit hit)
{
    switch (hit.kind)
    {
    case IdentifyHit::Kind::Sha1: Put(m_sha1, std::move(hit)); break;
    case IdentifyHit::Kind::Md5: Put(m_md5, std::move(hit)); break;
    case IdentifyHit::Kind::SetName: Put(m_sets, std::move(hit)); break;
    case IdentifyHit::Kind::Crc32:
    {
        std::vector<IdentifyHit>& list = m_crc[hit.key];
        list.push_back(std::move(hit));
        break;
    }
    }
}

const IdentifyHit* IdentifyHits::Find(const Single& map, std::string_view key)
{
    const auto found = map.find(key);
    return found == map.end() ? nullptr : &found->second;
}

const std::vector<IdentifyHit>* IdentifyHits::Crc32(std::string_view key) const
{
    const auto found = m_crc.find(key);
    return found == m_crc.end() ? nullptr : &found->second;
}

std::size_t IdentifyHits::Count() const
{
    std::size_t count = m_sha1.size() + m_md5.size() + m_sets.size();
    for (const auto& [key, list] : m_crc)
        count += list.size();
    return count;
}

} // namespace RetroManager
