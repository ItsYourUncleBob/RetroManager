#include "Scraper/Pixelcade/PixelcadeNames.h"

#include <algorithm>
#include <unordered_set>

#include "GameNames/TitleText.h"

namespace RetroManager
{

std::string PixelcadeNames::Normalize(std::string_view text)
{
    const std::string folded = TitleText::Fold(TitleText::RemoveBrackets(text));
    std::string out;
    for (const std::string& word : TitleText::SplitWords(folded))
    {
        if (!out.empty())
            out += ' ';
        out += word;
    }
    return out;
}

std::vector<std::string> PixelcadeNames::Words(std::string_view normalized)
{
    std::vector<std::string> words;
    std::size_t start = 0;
    while (start < normalized.size())
    {
        const std::size_t end = normalized.find(' ', start);
        const std::size_t stop = end == std::string_view::npos ? normalized.size() : end;
        if (stop > start)
            words.emplace_back(normalized.substr(start, stop - start));
        start = stop + 1;
    }
    return words;
}

double PixelcadeNames::FuzzyScore(std::string_view entry, std::string_view candidate)
{
    if (entry.empty() || candidate.empty())
        return 0.0;
    if (entry == candidate)
        return 1.0;
    const double ratio = static_cast<double>(entry.size()) / static_cast<double>(candidate.size());
    if (candidate.size() > entry.size() && candidate.starts_with(entry) && candidate[entry.size()] == ' ')
        // Below the confident threshold on purpose: a name that only starts the file's name is often another game (a sequel, a subtitle), so it
        // is offered for review and never applied on its own. (The old tool scored this 0.85 and more.)
        return 0.70 + 0.14 * ratio;
    const std::string padded = " " + std::string(candidate) + " ";
    if (padded.find(" " + std::string(entry) + " ") != std::string::npos)
        return 0.65 + 0.15 * ratio;
    const std::vector<std::string> entryWords = Words(entry);
    const std::vector<std::string> candidateWords = Words(candidate);
    if (entryWords.empty() || candidateWords.empty())
        return 0.0;
    const std::unordered_set<std::string> have(candidateWords.begin(), candidateWords.end());
    int shared = 0;
    for (const std::string& word : entryWords)
        if (have.contains(word))
            ++shared;
    return 0.40 * static_cast<double>(shared) / static_cast<double>(entryWords.size());
}

} // namespace RetroManager
