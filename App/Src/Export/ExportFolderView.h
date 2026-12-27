#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "Export/ExportDestinationView.h"

namespace RetroManager
{

// The destination as it is on disk (a local folder or a mapped share). By default each question is a stat. Preload lists the system
// folders below roms once, and then the questions about files in them are answered from the listing (Export Data reads a whole tree
// once, which is much faster than a stat per file on a share). A file the listing does not hold is not there.
class ExportFolderView : public ExportDestinationView
{
public:
    explicit ExportFolderView(std::filesystem::path root) : m_root(std::move(root)) {}

    // Lists "roms/<folder>" for each folder name (a missing one is simply empty). An Error (a folder that cannot be read, cancel) leaves
    // that folder to be answered by stat.
    [[nodiscard]] std::expected<void, GenericData::Error> Preload(const std::vector<std::string>& systemFolders, const std::atomic<bool>* cancel);

    [[nodiscard]] ExportDestinationFile Find(std::string_view path) const override;
    [[nodiscard]] std::expected<std::optional<std::string>, GenericData::Error> ReadText(std::string_view path) const override;

    [[nodiscard]] std::size_t PreloadedCount() const { return m_files.size(); }

private:
    [[nodiscard]] static ExportDestinationFile Stat(const std::filesystem::path& path);
    [[nodiscard]] const std::string* PreloadedPrefixOf(std::string_view path) const;

    std::filesystem::path m_root;
    std::unordered_map<std::string, ExportDestinationFile> m_files;
    // "roms/snes/" for each folder that was listed completely.
    std::vector<std::string> m_listedPrefixes;
};

} // namespace RetroManager
