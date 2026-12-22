#include "Import/ImportMediaResolver.h"

#include <algorithm>
#include <set>

#include "Import/ImportMediaKinds.h"

namespace RetroManager
{

namespace
{

std::string Lower(std::string_view text)
{
    std::string result(text);
    for (char& c : result)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

void ReplaceAll(std::string& text, std::string_view what, std::string_view with)
{
    std::size_t at = 0;
    while ((at = text.find(what, at)) != std::string::npos)
    {
        text.replace(at, what.size(), with);
        at += with.size();
    }
}

bool MatchFrom(std::string_view pattern, std::string_view name)
{
    // Iterative wildcard match with backtracking to the last '*'.
    std::size_t p = 0;
    std::size_t n = 0;
    std::size_t star = std::string_view::npos;
    std::size_t mark = 0;
    while (n < name.size())
    {
        if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n]))
        {
            ++p;
            ++n;
        }
        else if (p < pattern.size() && pattern[p] == '*')
        {
            star = p++;
            mark = n;
        }
        else if (star != std::string_view::npos)
        {
            p = star + 1;
            n = ++mark;
        }
        else
            return false;
    }
    while (p < pattern.size() && pattern[p] == '*')
        ++p;
    return p == pattern.size();
}

} // namespace

ImportMediaResolver::ImportMediaResolver(const FileSource& source, const ImportSourceInfo& info, std::string systemFolder)
    : m_source(source), m_info(info), m_systemFolder(std::move(systemFolder))
{
}

bool ImportMediaResolver::GlobMatches(std::string_view pattern, std::string_view name)
{
    return MatchFrom(Lower(pattern), Lower(name));
}

std::string ImportMediaResolver::BaseName(std::string_view romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    const std::string_view file = slash == std::string_view::npos ? romPath : romPath.substr(slash + 1);
    const std::size_t dot = file.find_last_of('.');
    return std::string(dot == std::string_view::npos || dot == 0 ? file : file.substr(0, dot));
}

const ImportMediaResolver::Directory& ImportMediaResolver::List(const std::string& relativeDirectory)
{
    auto found = m_directories.find(relativeDirectory);
    if (found != m_directories.end())
        return found->second;
    Directory directory;
    const std::string share = m_source.ResolveSharePath(m_systemFolder, relativeDirectory);
    if (m_source.IsDirectory(share))
    {
        std::expected<std::vector<FileEntry>, GenericData::Error> entries = m_source.ListDirectory(share);
        if (entries)
        {
            directory.exists = true;
            for (const FileEntry& entry : *entries)
            {
                if (entry.kind == FileKind::File)
                    directory.files.emplace_back(Lower(entry.name), entry.name);
            }
            std::sort(directory.files.begin(), directory.files.end());
        }
    }
    return m_directories.emplace(relativeDirectory, std::move(directory)).first->second;
}

bool ImportMediaResolver::FileExists(const std::string& relativePath)
{
    const std::size_t slash = relativePath.find_last_of("/\\");
    if (slash == std::string::npos || relativePath.find('\\') != std::string::npos)
        return m_source.IsFile(m_source.ResolveSharePath(m_systemFolder, relativePath));
    const Directory& listing = List(relativePath.substr(0, slash));
    if (!listing.exists)
        return false;
    const std::string name = relativePath.substr(slash + 1);
    const std::string lowerName = Lower(name);
    auto it = std::lower_bound(listing.files.begin(), listing.files.end(), lowerName, [](const auto& file, const std::string& key) { return file.first < key; });
    bool sameLetters = false;
    for (; it != listing.files.end() && it->first == lowerName; ++it)
    {
        if (it->second == name)
            return true;
        sameLetters = true;
    }
    // Only a name that differs in case from a listed one needs the source to decide (a case-insensitive file system would say yes).
    return sameLetters && m_source.IsFile(m_source.ResolveSharePath(m_systemFolder, relativePath));
}

std::string ImportMediaResolver::FindByGlob(const std::string& directory, const std::string& glob)
{
    const Directory& listing = List(directory);
    if (!listing.exists)
        return {};
    const std::string lowerGlob = Lower(glob);
    const std::size_t wildcard = lowerGlob.find_first_of("*?");
    const std::string prefix = lowerGlob.substr(0, wildcard);
    auto it = std::lower_bound(listing.files.begin(), listing.files.end(), prefix, [](const auto& file, const std::string& key) { return file.first < key; });
    std::string best;
    for (; it != listing.files.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
    {
        if (!MatchFrom(lowerGlob, it->first))
            continue;
        // The old listing was in name order: the first name by bytes wins among the matches.
        if (best.empty() || it->second < best)
            best = it->second;
    }
    if (best.empty())
        return {};
    return directory.empty() ? best : directory + "/" + best;
}

std::string ImportMediaResolver::FindWithPattern(const std::string& pattern, std::string_view tag, const std::string& baseName)
{
    std::string relative = pattern;
    ReplaceAll(relative, "{Tag}", tag);
    ReplaceAll(relative, "{GameName}", baseName);
    const std::size_t slash = relative.rfind('/');
    const std::string directory = slash == std::string::npos ? std::string() : relative.substr(0, slash);
    const std::string glob = slash == std::string::npos ? relative : relative.substr(slash + 1);
    return FindByGlob(directory, glob);
}

void ImportMediaResolver::AddManualFallback(std::vector<ImportMediaFile>& result, std::string_view romPath, bool manualExcluded)
{
    // Batocera's own tools never write a <manual> tag; the front end finds a PDF in manuals/<name>.* on disk, so probe that fixed place
    // whenever no entry of the map named a manual, unless the source excludes manuals.
    if (manualExcluded)
        return;
    for (const ImportMediaFile& file : result)
    {
        if (file.tag == "manual")
            return;
    }
    const std::string base = BaseName(romPath);
    if (base.empty())
        return;
    const std::string found = FindWithPattern("manuals/{GameName}.*", "", base);
    if (!found.empty())
        result.push_back({"manual", found});
}

std::vector<ImportMediaFile> ImportMediaResolver::FromGameList(const GameListEntry& entry)
{
    std::vector<ImportMediaFile> result;
    bool manualExcluded = false;
    const auto& mediaPaths = entry.mediaPaths;
    if (m_info.mapEntries.empty())
    {
        // Nothing configured: everything the gamelist recorded, tag for tag.
        for (const auto& [tag, path] : mediaPaths)
            result.push_back({tag, path});
    }
    else if (m_info.mode == MetaDataListMode::Include)
    {
        for (const auto& [srcTagRaw, dstTagRaw] : m_info.mapEntries)
        {
            const std::string srcTag = Lower(srcTagRaw);
            if (srcTag.empty())
                continue;
            const auto found = mediaPaths.find(srcTag);
            if (found == mediaPaths.end() || found->second.empty())
                continue;
            result.push_back({dstTagRaw.empty() ? srcTag : Lower(dstTagRaw), found->second});
        }
    }
    else
    {
        std::set<std::string> excluded;
        for (const auto& entryPair : m_info.mapEntries)
        {
            if (!entryPair.first.empty())
                excluded.insert(Lower(entryPair.first));
        }
        manualExcluded = excluded.contains("manual");
        for (const auto& [tag, path] : mediaPaths)
        {
            if (!excluded.contains(tag))
                result.push_back({tag, path});
        }
    }

    // A path to a file the source does not have is dropped.
    std::size_t kept = 0;
    for (std::size_t i = 0; i < result.size(); ++i)
    {
        if (FileExists(result[i].path))
            result[kept++] = std::move(result[i]);
    }
    result.resize(kept);
    AddManualFallback(result, entry.romPath, manualExcluded);
    return result;
}

std::vector<ImportMediaFile> ImportMediaResolver::FromPattern(std::string_view romPath)
{
    std::vector<ImportMediaFile> result;
    const std::string base = BaseName(romPath);
    if (base.empty())
        return result;
    bool manualExcluded = false;
    if (m_info.mapEntries.empty() || m_info.mode == MetaDataListMode::Exclude)
    {
        // No rules or Exclude mode: every standard tag except the excluded ones. A custom tag cannot be found this way (there is no
        // {Tag} value to try for it); an Include entry names it.
        std::set<std::string> excluded;
        for (const auto& entryPair : m_info.mapEntries)
        {
            if (!entryPair.first.empty())
                excluded.insert(Lower(entryPair.first));
        }
        manualExcluded = excluded.contains("manual");
        for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
        {
            const std::string tag(ImportMediaKinds::Tag(i));
            if (excluded.contains(tag))
                continue;
            const std::string found = FindWithPattern(m_info.mediaSearchPattern, tag, base);
            if (!found.empty())
                result.push_back({tag, found});
        }
    }
    else
    {
        for (const auto& [srcTagRaw, dstTagRaw] : m_info.mapEntries)
        {
            const std::string srcTag = Lower(srcTagRaw);
            if (srcTag.empty())
                continue;
            const std::string found = FindWithPattern(m_info.mediaSearchPattern, srcTag, base);
            if (found.empty())
                continue;
            result.push_back({dstTagRaw.empty() ? srcTag : Lower(dstTagRaw), found});
        }
    }
    AddManualFallback(result, romPath, manualExcluded);
    return result;
}

} // namespace RetroManager
