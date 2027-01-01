#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "BlockHasher.h"
#include "Identify/DatEntrySink.h"
#include "ImageTool/MergeOfficialTitle.h"

namespace RetroManager
{

// The official lists of one system (No-Intro, Redump DATs), looked up by content and by name.
class MergeOfficialList : public DatEntrySink
{
public:
    // Reads every *.dat of the folder, when there is one. Returns what could not be read.
    std::vector<std::string> Load(const std::filesystem::path& folder);

    void OnEntry(const DatEntry& entry) override;

    bool IsEmpty() const { return m_titles.empty(); }
    // The title that has a file with this content, or null.
    const MergeOfficialTitle* FindContent(const GenericData::HashResult& hashes) const;
    // The title of this name (a file name without its extension), without regard to ASCII case, or null.
    const MergeOfficialTitle* FindName(std::string_view stem) const;
    // FindName without the tags that mark a translation: "Game (Japan) [T-En by Someone]" is found as "Game (Japan)".
    const MergeOfficialTitle* FindOriginal(std::string_view stem) const;
    [[nodiscard]] static std::string WithoutTranslationTags(std::string_view stem);

private:
    std::vector<MergeOfficialTitle> m_titles;
    std::unordered_map<std::string, std::size_t> m_byHash;
    // For content that is known by CRC-32 and size only.
    std::unordered_map<std::string, std::size_t> m_byCrc;
    std::unordered_map<std::string, std::size_t> m_byName;
};

} // namespace RetroManager
