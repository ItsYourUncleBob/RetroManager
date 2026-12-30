#include "Import/Legacy/LegacyReport.h"

#include <algorithm>

namespace RetroManager
{

namespace
{

template <class Map>
auto& Entry(Map& map, std::string_view key)
{
    auto found = map.find(key);
    if (found == map.end())
        found = map.emplace(std::string(key), typename Map::mapped_type{}).first;
    return found->second;
}

} // namespace

void LegacyReport::Read(std::string_view kind, std::size_t count)
{
    Entry(m_kinds, kind).read += count;
}

void LegacyReport::Converted(std::string_view kind, std::size_t count)
{
    Entry(m_kinds, kind).converted += count;
}

void LegacyReport::Skipped(std::string_view kind, std::string_view reason, std::string_view example, std::size_t count)
{
    Entry(m_kinds, kind).skipped += count;
    AddProblem(kind, reason, example, count);
}

void LegacyReport::NotCarried(std::string_view kind, std::string_view reason, std::string_view example, std::size_t count)
{
    AddProblem(kind, reason, example, count);
}

void LegacyReport::AddProblem(std::string_view kind, std::string_view reason, std::string_view example, std::size_t count)
{
    std::string key(kind);
    key += '\n';
    key += reason;
    auto found = m_problemIndex.find(key);
    if (found == m_problemIndex.end())
    {
        found = m_problemIndex.emplace(std::move(key), m_problems.size()).first;
        m_problems.push_back(Problem{std::string(kind), std::string(reason), 0, {}});
    }
    Problem& problem = m_problems[found->second];
    problem.count += count;
    if (!example.empty() && problem.examples.size() < MaxExamples)
        problem.examples.emplace_back(example);
}

void LegacyReport::UnknownProperty(std::string_view className, std::string_view property)
{
    std::string key(className);
    key += '.';
    key += property;
    ++Entry(m_unknownProperties, key);
}

void LegacyReport::UnknownClass(std::string_view className)
{
    ++Entry(m_unknownClasses, className);
}

void LegacyReport::Note(std::string text)
{
    if (std::ranges::find(m_notes, text) == m_notes.end())
        m_notes.push_back(std::move(text));
}

LegacyReport::KindCounts LegacyReport::Counts(std::string_view kind) const
{
    const auto found = m_kinds.find(kind);
    return found == m_kinds.end() ? KindCounts{} : found->second;
}

const LegacyReport::Problem* LegacyReport::FindProblem(std::string_view kind, std::string_view reason) const
{
    for (const Problem& problem : m_problems)
    {
        if (problem.kind == kind && problem.reason == reason)
            return &problem;
    }
    return nullptr;
}

} // namespace RetroManager
