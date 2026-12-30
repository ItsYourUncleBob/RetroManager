#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// What an import of an old project read, converted and skipped, by kind (the old class name, or "Class.Property" for a property that is not carried).
// A plain value, filled by the reader and the converter and turned into text by LegacyReportText.
class LegacyReport
{
public:
    struct KindCounts
    {
        std::size_t read = 0;
        std::size_t converted = 0;
        std::size_t skipped = 0;
    };

    // One reason something was skipped or not carried, how often, and the first few examples (neutral descriptions: a system id and a ROM file
    // name, an item name).
    struct Problem
    {
        std::string kind;
        std::string reason;
        std::size_t count = 0;
        std::vector<std::string> examples;
    };

    static constexpr std::size_t MaxExamples = 3;

    void Read(std::string_view kind, std::size_t count = 1);
    void Converted(std::string_view kind, std::size_t count = 1);
    // `count` objects of the kind are not in the new project, for `reason`. `example` is kept for the first MaxExamples calls of the same reason.
    void Skipped(std::string_view kind, std::string_view reason, std::string_view example = {}, std::size_t count = 1);
    // Something that is not carried but is not an object: a property value, a reference. Listed like a skip but not counted as one.
    void NotCarried(std::string_view kind, std::string_view reason, std::string_view example = {}, std::size_t count = 1);
    // A property or class this version does not know ("BatoceraGame.Foo"): counted, never a failure.
    void UnknownProperty(std::string_view className, std::string_view property);
    void UnknownClass(std::string_view className);
    // A line for the user ("check the scrape cache folder").
    void Note(std::string text);

    [[nodiscard]] KindCounts Counts(std::string_view kind) const;
    [[nodiscard]] const std::map<std::string, KindCounts, std::less<>>& Kinds() const { return m_kinds; }
    [[nodiscard]] const std::vector<Problem>& Problems() const { return m_problems; }
    // The problem with this kind and reason, or null.
    [[nodiscard]] const Problem* FindProblem(std::string_view kind, std::string_view reason) const;
    [[nodiscard]] const std::map<std::string, std::size_t, std::less<>>& UnknownProperties() const { return m_unknownProperties; }
    [[nodiscard]] const std::map<std::string, std::size_t, std::less<>>& UnknownClasses() const { return m_unknownClasses; }
    [[nodiscard]] const std::vector<std::string>& Notes() const { return m_notes; }

private:
    void AddProblem(std::string_view kind, std::string_view reason, std::string_view example, std::size_t count);

    std::map<std::string, KindCounts, std::less<>> m_kinds;
    std::vector<Problem> m_problems;
    std::map<std::string, std::size_t, std::less<>> m_problemIndex;
    std::map<std::string, std::size_t, std::less<>> m_unknownProperties;
    std::map<std::string, std::size_t, std::less<>> m_unknownClasses;
    std::vector<std::string> m_notes;
};

} // namespace RetroManager
