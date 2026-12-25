#include "Identify/DatHitSink.h"

#include "StringUtil.h"

namespace RetroManager
{

void DatHitSink::Add(IdentifyHit::Kind kind, const std::string& key, const DatEntry& entry, const DatRom* rom)
{
    std::string seenKey(1, static_cast<char>('0' + static_cast<int>(kind)));
    seenKey += key;
    if (kind == IdentifyHit::Kind::Crc32)
    {
        seenKey += '|';
        seenKey += entry.name;
    }
    if (!m_seen.insert(std::move(seenKey)).second)
        return;
    IdentifyHit hit;
    hit.kind = kind;
    hit.key = key;
    hit.entryName = entry.name;
    hit.description = entry.description;
    if (rom != nullptr)
        hit.romName = rom->name;
    hit.group = m_group;
    hit.fileIndex = m_fileIndex;
    m_hits.push_back(std::move(hit));
}

void DatHitSink::OnEntry(const DatEntry& entry)
{
    for (const DatRom& rom : entry.roms)
    {
        if (!rom.sha1.empty() && m_wanted.sha1.contains(rom.sha1))
            Add(IdentifyHit::Kind::Sha1, rom.sha1, entry, &rom);
        if (!rom.md5.empty() && m_wanted.md5.contains(rom.md5))
            Add(IdentifyHit::Kind::Md5, rom.md5, entry, &rom);
        if (!rom.crc32.empty() && m_wanted.crc32.contains(rom.crc32))
            Add(IdentifyHit::Kind::Crc32, rom.crc32, entry, &rom);
    }
    if (!m_wanted.setNames.empty())
    {
        const std::string set = GenericData::StringUtil::ToLowerAscii(entry.name);
        if (m_wanted.setNames.contains(set))
            Add(IdentifyHit::Kind::SetName, set, entry, nullptr);
    }
}

std::vector<IdentifyHit> DatHitSink::TakeHits(const std::string& fallbackName)
{
    for (IdentifyHit& hit : m_hits)
        hit.datName = m_datName.empty() ? fallbackName : m_datName;
    return std::move(m_hits);
}

} // namespace RetroManager
