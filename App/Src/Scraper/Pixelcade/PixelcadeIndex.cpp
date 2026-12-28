#include "Scraper/Pixelcade/PixelcadeIndex.h"

#include <algorithm>

#include "Path.h"
#include "Scraper/Pixelcade/PixelcadeNames.h"
#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

bool IsMarqueeExtension(const std::string& lowerExtension)
{
    return lowerExtension == ".jpg" || lowerExtension == ".jpeg" || lowerExtension == ".png";
}

} // namespace

std::filesystem::path PixelcadeIndex::ResolveFolder(const std::string& configured, const std::filesystem::path& projectFolder)
{
    if (configured.empty())
        return {};
    std::filesystem::path folder = GenericData::Path::FromUtf8(configured);
    if (folder.is_relative() && !projectFolder.empty())
        folder = projectFolder / folder;
    return folder.lexically_normal();
}

std::string PixelcadeIndex::StateText() const
{
    switch (m_state)
    {
    case State::NotSet: return "the Pixelcade marquees folder is not set";
    case State::FolderMissing: return "the Pixelcade marquees folder '" + GenericData::Path::ToUtf8(m_folder) + "' does not exist or cannot be read";
    case State::Ready: break;
    }
    return {};
}

std::vector<std::string> PixelcadeIndex::HyphenatedIds(const std::vector<std::string>& ids)
{
    std::vector<std::string> out;
    for (const std::string& id : ids)
    {
        std::string lower = TitleText::Lower(id);
        if (lower.find('-') != std::string::npos && std::find(out.begin(), out.end(), lower) == out.end())
            out.push_back(std::move(lower));
    }
    // The longest first, so that the first one that fits is the longest.
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
    return out;
}

PixelcadeIndex PixelcadeIndex::Scan(const std::filesystem::path& folder, const std::vector<std::string>& hyphenatedIds)
{
    PixelcadeIndex index;
    if (folder.empty())
        return index;
    index.m_folder = folder;
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec))
    {
        index.m_state = State::FolderMissing;
        index.m_problem = ec ? ec.message() : "not a folder";
        return index;
    }
    std::filesystem::directory_iterator it(folder, ec);
    if (ec)
    {
        index.m_state = State::FolderMissing;
        index.m_problem = ec.message();
        return index;
    }
    index.m_state = State::Ready;
    for (const std::filesystem::directory_iterator end; it != end; it.increment(ec))
    {
        if (ec)
            break;
        std::error_code entryError;
        if (!it->is_regular_file(entryError))
            continue;
        const std::filesystem::path& path = it->path();
        if (!IsMarqueeExtension(TitleText::Lower(GenericData::Path::ToUtf8(path.extension()))))
            continue;
        const std::string stem = GenericData::Path::ToUtf8(path.stem());
        const std::string lowerStem = TitleText::Lower(stem);
        std::size_t dash = stem.find('-');
        for (const std::string& id : hyphenatedIds)
            if (lowerStem.size() > id.size() + 1 && lowerStem.starts_with(id) && lowerStem[id.size()] == '-')
            {
                dash = id.size();
                break;
            }
        if (dash == std::string::npos || dash == 0 || dash + 1 >= stem.size())
            continue;
        PixelcadeFile file;
        file.fileName = GenericData::Path::ToUtf8(path.filename());
        file.rom = stem.substr(dash + 1);
        file.normalized = PixelcadeNames::Normalize(file.rom);
        file.path = path;
        index.m_systems[lowerStem.substr(0, dash)].files.push_back(std::move(file));
        ++index.m_fileCount;
    }
    for (auto& [id, system] : index.m_systems)
    {
        std::sort(system.files.begin(), system.files.end(), [](const PixelcadeFile& a, const PixelcadeFile& b) { return a.fileName < b.fileName; });
        for (std::uint32_t i = 0; i < system.files.size(); ++i)
        {
            system.byRom[system.files[i].rom].push_back(i);
            std::vector<std::string> words = PixelcadeNames::Words(system.files[i].normalized);
            std::sort(words.begin(), words.end());
            words.erase(std::unique(words.begin(), words.end()), words.end());
            for (const std::string& word : words)
                system.byWord[word].push_back(i);
        }
    }
    return index;
}

const PixelcadeSystemFiles* PixelcadeIndex::Find(std::string_view pixelcadeId) const
{
    const auto found = m_systems.find(TitleText::Lower(pixelcadeId));
    return found == m_systems.end() ? nullptr : &found->second;
}

} // namespace RetroManager
