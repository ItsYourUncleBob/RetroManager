#include "ImageTool/MergeTitleIndex.h"

#include <algorithm>
#include <array>

#include "GameNames/GameTitleMatcher.h"
#include "GameNames/TitleText.h"
#include "StringUtil.h"

namespace RetroManager
{

namespace
{

// Below this the matcher also takes a title with and without a subtitle for the same, which are often two games.
constexpr float SameTitle = 0.97f;

// The keys a title is filed under: its words, or the whole text when it has none (a title in another script).
std::vector<std::string> WordKeys(const GameTitleKey& key, std::string_view title)
{
    std::vector<std::string> keys;
    for (const GameTitleVariant& variant : key.Variants())
    {
        if (!variant.identitySig.empty())
            keys.push_back(GenericData::StringUtil::Join(variant.identitySig, " "));
    }
    if (keys.empty() && !title.empty())
        keys.push_back("=" + GenericData::StringUtil::ToLowerUnicode(title));
    return keys;
}

} // namespace

std::string MergeTitleIndex::MediaTags(std::string_view fileStem)
{
    static constexpr std::array<std::pair<std::string_view, char>, 6> Kinds = {
        {{"disc", 'd'}, {"disk", 'd'}, {"cd", 'd'}, {"side", 's'}, {"tape", 't'}, {"part", 'p'}}};
    std::vector<std::string> tags;
    for (std::size_t open = fileStem.find_first_of("(["); open != std::string_view::npos; open = fileStem.find_first_of("([", open + 1))
    {
        const std::size_t close = fileStem.find_first_of(")]", open);
        if (close == std::string_view::npos)
            break;
        const std::vector<std::string> words = TitleText::SplitWords(TitleText::Fold(fileStem.substr(open + 1, close - open - 1)));
        for (std::size_t i = 0; i < words.size(); ++i)
        {
            for (const auto& [kind, letter] : Kinds)
            {
                // "disc 2", "side b" or "disc2".
                if (words[i] == kind && i + 1 < words.size())
                    tags.push_back(letter + words[i + 1]);
                else if (words[i].size() > kind.size() && words[i].starts_with(kind)
                         && words[i].find_first_not_of("0123456789", kind.size()) == std::string::npos)
                    tags.push_back(letter + words[i].substr(kind.size()));
            }
        }
    }
    std::ranges::sort(tags);
    return GenericData::StringUtil::Join(tags, " ");
}

void MergeTitleIndex::Add(std::string_view title, std::string_view fileStem, const std::string& where)
{
    Entry entry;
    entry.key.AddTitle(title);
    entry.tags = MediaTags(fileStem);
    entry.where = where;
    for (const std::string& words : WordKeys(entry.key, title))
        m_byWords[words].push_back(m_entries.size());
    m_entries.push_back(std::move(entry));
}

std::optional<std::string> MergeTitleIndex::Find(std::string_view title, std::string_view fileStem) const
{
    GameTitleKey key;
    key.AddTitle(title);
    const std::string tags = MediaTags(fileStem);
    for (const std::string& words : WordKeys(key, title))
    {
        const auto found = m_byWords.find(words);
        if (found == m_byWords.end())
            continue;
        for (const std::size_t index : found->second)
        {
            const Entry& entry = m_entries[index];
            if (!tags.empty() && !entry.tags.empty() && tags != entry.tags)
                continue;
            if (words.starts_with('=') || GameTitleMatcher::Score(key, entry.key) >= SameTitle)
                return entry.where;
        }
    }
    return std::nullopt;
}

} // namespace RetroManager
