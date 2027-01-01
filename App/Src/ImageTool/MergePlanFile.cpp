#include "ImageTool/MergePlanFile.h"

#include <array>
#include <cstdio>
#include <format>
#include <system_error>

#include "CsvUtil.h"
#include "GameLists/GameListReplacer.h"
#include "ImageTool/ExtractDestination.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::CsvUtil;
using GenericData::Error;
using GenericData::StringUtil;

namespace
{

struct Column
{
    std::string_view name;
    std::string MergePlanRow::*value;
};

constexpr std::array<Column, 9> Columns = {{{"action", &MergePlanRow::action},
                                            {"system", &MergePlanRow::system},
                                            {"source", &MergePlanRow::source},
                                            {"target", &MergePlanRow::target},
                                            {"name", &MergePlanRow::name},
                                            {"size", &MergePlanRow::size},
                                            {"hash", &MergePlanRow::hash},
                                            {"reason", &MergePlanRow::reason},
                                            {"matched", &MergePlanRow::matched}}};

// The separator of the header line: the character after its first word.
char SeparatorOf(std::string_view text)
{
    const std::string_view header = text.substr(0, text.find_first_of("\r\n"));
    const std::size_t at = header.find_first_of(",;\t");
    return at == std::string_view::npos ? ',' : header[at];
}

} // namespace

std::string_view MergePlanFile::ActionText(MergeAction action)
{
    switch (action)
    {
    case MergeAction::Add: return "add";
    case MergeAction::Present: return "present";
    case MergeAction::PossibleDuplicate: return "possible duplicate";
    case MergeAction::NotAGame: return "not a game";
    case MergeAction::Review: return "review";
    }
    return "review";
}

std::string MergePlanFile::Text(std::span<const MergePlanRow> rows)
{
    std::vector<CsvUtil::Row> table(1);
    table.reserve(rows.size() + 1);
    for (const Column& column : Columns)
        table.front().emplace_back(column.name);
    for (const MergePlanRow& row : rows)
    {
        CsvUtil::Row& fields = table.emplace_back();
        for (const Column& column : Columns)
            fields.push_back(row.*column.value);
    }
    return "\xEF\xBB\xBF" + CsvUtil::Write(table);
}

std::expected<void, Error> MergePlanFile::Write(const std::filesystem::path& file, std::span<const MergePlanRow> rows)
{
    const std::string text = Text(rows);
    const std::filesystem::path target = ExtractDestination::ForFileFunctions(file);
    std::FILE* stream = nullptr;
    // "x": fails when the file is there.
    if (_wfopen_s(&stream, target.c_str(), L"wbx") != 0 || stream == nullptr)
        return std::unexpected(Error("the plan cannot be created (is it there already?)"));
    const bool written = std::fwrite(text.data(), 1, text.size(), stream) == text.size();
    const bool closed = std::fclose(stream) == 0;
    if (!written || !closed)
    {
        std::error_code code;
        std::filesystem::remove(target, code);
        return std::unexpected(Error("the plan cannot be written"));
    }
    return {};
}

std::expected<std::vector<MergePlanRow>, Error> MergePlanFile::Parse(std::string_view text)
{
    if (!StringUtil::IsValidUtf8(text) || text.find('\0') != std::string_view::npos)
        return std::unexpected(Error("the plan is not UTF-8 text (save it as \"CSV UTF-8\")"));
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    const std::expected<std::vector<CsvUtil::Row>, Error> table = CsvUtil::Parse(text, SeparatorOf(text));
    if (!table)
        return std::unexpected(table.error());
    if (table->empty())
        return std::unexpected(Error("the plan is empty"));
    std::array<std::size_t, Columns.size()> positions{};
    const CsvUtil::Row& header = table->front();
    for (std::size_t c = 0; c < Columns.size(); ++c)
    {
        std::size_t at = 0;
        while (at < header.size() && !StringUtil::EqualsIgnoreCase(StringUtil::Trim(header[at]), Columns[c].name))
            ++at;
        if (at == header.size())
            return std::unexpected(Error(std::format("the plan has no column '{}'", Columns[c].name)));
        positions[c] = at;
    }
    std::vector<MergePlanRow> rows;
    rows.reserve(table->size() - 1);
    for (std::size_t r = 1; r < table->size(); ++r)
    {
        const CsvUtil::Row& fields = (*table)[r];
        MergePlanRow row;
        for (std::size_t c = 0; c < Columns.size(); ++c)
        {
            if (positions[c] < fields.size())
                row.*Columns[c].value = fields[positions[c]];
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

std::expected<std::vector<MergePlanRow>, Error> MergePlanFile::Read(const std::filesystem::path& file)
{
    const std::optional<std::string> bytes = GameListReplacer::ReadBytes(ExtractDestination::ForFileFunctions(file));
    if (!bytes)
        return std::unexpected(Error("the plan cannot be read"));
    return Parse(*bytes);
}

} // namespace RetroManager
