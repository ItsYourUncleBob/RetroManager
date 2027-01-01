#pragma once

#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "ImageTool/MergeAction.h"
#include "ImageTool/MergePlanRow.h"

namespace RetroManager
{

// The plan of a merge: CSV, UTF-8 with a byte order mark and CR LF, the columns action, system, source, target, name, size, hash,
// reason, matched.
class MergePlanFile
{
public:
    MergePlanFile() = delete;

    [[nodiscard]] static std::string_view ActionText(MergeAction action);
    [[nodiscard]] static std::string Text(std::span<const MergePlanRow> rows);
    // Writes a new file. A file that is there is never written over.
    [[nodiscard]] static std::expected<void, GenericData::Error> Write(const std::filesystem::path& file, std::span<const MergePlanRow> rows);

    // The rows of a plan as a spreadsheet may have saved it: the columns in any order (further ones are ignored), separated by commas,
    // semicolons or tabs. An Error when it is not UTF-8, is not CSV or lacks a column.
    [[nodiscard]] static std::expected<std::vector<MergePlanRow>, GenericData::Error> Parse(std::string_view text);
    [[nodiscard]] static std::expected<std::vector<MergePlanRow>, GenericData::Error> Read(const std::filesystem::path& file);
};

} // namespace RetroManager
