#include "Scraper/Pixelcade/PixelcadeMatcher.h"

#include <algorithm>

#include "Scraper/Pixelcade/PixelcadeNames.h"

namespace RetroManager
{

namespace
{

std::string RomStem(std::string_view romFileName)
{
    const std::size_t slash = romFileName.find_last_of("/\\");
    std::string_view name = slash == std::string_view::npos ? romFileName : romFileName.substr(slash + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot != std::string_view::npos && dot > 0)
        name = name.substr(0, dot);
    return std::string(name);
}

// The files that have every word of `entry`: the shortest list of its words, filtered later by the score. No file when a word is unknown.
void AddCandidates(const PixelcadeSystemFiles& system, const std::string& entry, std::vector<std::uint32_t>& out)
{
    if (entry.empty())
        return;
    const std::vector<std::string> words = PixelcadeNames::Words(entry);
    const std::vector<std::uint32_t>* best = nullptr;
    for (const std::string& word : words)
    {
        const auto found = system.byWord.find(word);
        if (found == system.byWord.end())
            return;
        if (best == nullptr || found->second.size() < best->size())
            best = &found->second;
    }
    if (best != nullptr)
        out.insert(out.end(), best->begin(), best->end());
}

} // namespace

const char* PixelcadeMatcher::KindName(PixelcadeMatch::Kind kind)
{
    switch (kind)
    {
    case PixelcadeMatch::Kind::Confident: return "confident";
    case PixelcadeMatch::Kind::Questionable: return "questionable";
    case PixelcadeMatch::Kind::None: break;
    }
    return "none";
}

PixelcadeMatch PixelcadeMatcher::Match(const PixelcadeIndex& index, std::string_view pixelcadeId, std::string_view romFileName, std::string_view title)
{
    PixelcadeMatch match;
    if (pixelcadeId.empty() || !index.Ready())
        return match;
    const PixelcadeSystemFiles* system = index.Find(pixelcadeId);
    if (system == nullptr)
        return match;

    const std::string stem = RomStem(romFileName);
    const std::string normRom = PixelcadeNames::Normalize(stem);
    const std::string normTitle = PixelcadeNames::Normalize(title);

    // The candidates: files with exactly this ROM part, and files that have all the words of the ROM name or of the title (any score of 0.5 or more
    // needs the entry's words all in the file's name: FuzzyScore).
    std::vector<std::uint32_t> candidates;
    if (!stem.empty())
        if (const auto exact = system->byRom.find(stem); exact != system->byRom.end())
            candidates.insert(candidates.end(), exact->second.begin(), exact->second.end());
    AddCandidates(*system, normRom, candidates);
    AddCandidates(*system, normTitle, candidates);
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());

    double bestScore = 0.0;
    const PixelcadeFile* best = nullptr;
    for (const std::uint32_t i : candidates)
    {
        const PixelcadeFile& file = system->files[i];
        double score;
        if (!stem.empty() && file.rom == stem)
            score = 1.0;
        else if (!file.normalized.empty() && (file.normalized == normRom || file.normalized == normTitle))
            score = 0.95;
        else
            score = std::max(PixelcadeNames::FuzzyScore(normRom, file.normalized), PixelcadeNames::FuzzyScore(normTitle, file.normalized));
        if (score < QuestionableMin)
            continue;
        // Candidates come in file-name order, so an equal score and an equal length keep the alphabetically first.
        const bool better = best == nullptr || score > bestScore || (score == bestScore && file.fileName.size() < best->fileName.size());
        if (better)
        {
            bestScore = score;
            best = &file;
        }
    }
    if (best == nullptr)
        return match;
    match.score = bestScore;
    match.file = best->path;
    match.fileName = best->fileName;
    match.kind = bestScore >= ConfidentMin ? PixelcadeMatch::Kind::Confident : PixelcadeMatch::Kind::Questionable;
    return match;
}

} // namespace RetroManager
