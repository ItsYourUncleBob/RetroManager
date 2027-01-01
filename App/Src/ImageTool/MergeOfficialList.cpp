#include "ImageTool/MergeOfficialList.h"

#include <algorithm>
#include <format>
#include <system_error>

#include "Identify/DatFileReader.h"
#include "Path.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

std::vector<std::string> MergeOfficialList::Load(const std::filesystem::path& folder)
{
    std::vector<std::string> problems;
    std::error_code code;
    if (!std::filesystem::is_directory(folder, code))
        return problems;
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator entry(folder, code), end; !code && entry != end; entry.increment(code))
    {
        if (StringUtil::EqualsIgnoreCase(GenericData::Path::ToUtf8(entry->path().extension()), ".dat"))
            files.push_back(entry->path());
    }
    if (code)
        problems.push_back(std::format("cannot list '{}': {}", GenericData::Path::ToNativeUtf8(folder), code.message()));
    std::ranges::sort(files);
    for (const std::filesystem::path& file : files)
    {
        const DatReadResult result = DatFileReader::Read(file, *this);
        if (result.unreadable || !result.IsDat())
            problems.push_back(std::format("'{}' is not a DAT file that can be read", GenericData::Path::ToUtf8(file.filename())));
        else if (result.malformed != 0)
            problems.push_back(std::format("'{}': {} entries could not be read", GenericData::Path::ToUtf8(file.filename()), result.malformed));
    }
    return problems;
}

void MergeOfficialList::OnEntry(const DatEntry& entry)
{
    const auto [named, isNew] = m_byName.emplace(StringUtil::ToLowerAscii(entry.name), m_titles.size());
    const std::size_t title = named->second;
    if (isNew)
        m_titles.push_back(MergeOfficialTitle{entry.name, {}, entry.roms.size()});
    // A title that is in two lists: what either says about its parent counts.
    if (m_titles[title].parent.empty() && !StringUtil::EqualsIgnoreCase(entry.cloneOf, entry.name))
        m_titles[title].parent = entry.cloneOf;
    for (const DatRom& rom : entry.roms)
    {
        // The strongest hash a file has stands for it.
        if (!rom.md5.empty())
            m_byHash.emplace("m" + rom.md5, title);
        else if (!rom.sha1.empty())
            m_byHash.emplace("s" + rom.sha1, title);
        else if (!rom.crc32.empty() && rom.size >= 0)
            m_byHash.emplace(std::format("c{}:{}", rom.crc32, rom.size), title);
        if (!rom.crc32.empty() && rom.size >= 0)
            m_byCrc.emplace(std::format("c{}:{}", rom.crc32, rom.size), title);
    }
}

const MergeOfficialTitle* MergeOfficialList::FindContent(const GenericData::HashResult& hashes) const
{
    for (const std::string& key : {"m" + StringUtil::ToLowerAscii(hashes.md5), "s" + StringUtil::ToLowerAscii(hashes.sha1),
                                   std::format("c{}:{}", StringUtil::ToLowerAscii(hashes.crc32), hashes.size)})
    {
        if (const auto found = m_byHash.find(key); found != m_byHash.end())
            return &m_titles[found->second];
    }
    // A collection's game list may give the CRC-32 alone.
    if (hashes.md5.empty() && hashes.sha1.empty())
    {
        if (const auto found = m_byCrc.find(std::format("c{}:{}", StringUtil::ToLowerAscii(hashes.crc32), hashes.size)); found != m_byCrc.end())
            return &m_titles[found->second];
    }
    return nullptr;
}

const MergeOfficialTitle* MergeOfficialList::FindName(std::string_view stem) const
{
    const auto found = m_byName.find(StringUtil::ToLowerAscii(stem));
    return found == m_byName.end() ? nullptr : &m_titles[found->second];
}

std::string MergeOfficialList::WithoutTranslationTags(std::string_view stem)
{
    std::string result;
    std::size_t at = 0;
    while (at < stem.size())
    {
        const std::size_t close = stem[at] == '(' ? stem.find(')', at) : stem[at] == '[' ? stem.find(']', at) : std::string_view::npos;
        if (close != std::string_view::npos)
        {
            // "(Translated En)", "(Translation)", "[T-En by ...]", "[T+Eng1.0]".
            const std::string tag = StringUtil::ToLowerAscii(stem.substr(at + 1, close - at - 1));
            if (tag.starts_with("translat") || tag.starts_with("t-") || tag.starts_with("t+"))
            {
                // One space stays between what was before and after the tag.
                while (result.ends_with(' '))
                    result.pop_back();
                at = close + 1;
                if (at < stem.size() && stem[at] != ' ')
                    result += ' ';
                continue;
            }
        }
        result += stem[at++];
    }
    return std::string(StringUtil::Trim(result));
}

const MergeOfficialTitle* MergeOfficialList::FindOriginal(std::string_view stem) const
{
    return FindName(WithoutTranslationTags(stem));
}

} // namespace RetroManager
