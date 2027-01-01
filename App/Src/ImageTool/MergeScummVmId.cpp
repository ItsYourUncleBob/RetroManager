#include "ImageTool/MergeScummVmId.h"

#include <algorithm>

#include "Import/RomScanner.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

namespace
{

constexpr std::int64_t MaxStartFileBytes = 1024;

bool IsIdText(std::string_view text)
{
    return !text.empty() && std::ranges::all_of(text, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}

} // namespace

bool MergeScummVmId::IsStartFile(std::string_view path)
{
    const std::string lower = StringUtil::ToLowerAscii(path);
    return lower.ends_with(".scummvm") || lower.ends_with(".svm");
}

std::optional<MergeScummVmId> MergeScummVmId::Read(const FileSource& source, const std::string& path)
{
    if (!IsStartFile(path) || !source.IsFile(path) || source.FileSize(path) > MaxStartFileBytes)
        return std::nullopt;
    const std::expected<std::vector<std::byte>, GenericData::Error> bytes = source.ReadFile(path);
    if (!bytes)
        return std::nullopt;
    std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    text = StringUtil::Trim(text.substr(0, text.find('\n')));

    MergeScummVmId result;
    const std::string stem = RomScanner::DefaultNameOf(SharePath::FileName(path));
    if (const std::size_t colon = text.find(':'); colon != std::string_view::npos && IsIdText(text.substr(0, colon)))
    {
        result.engine = StringUtil::ToLowerAscii(text.substr(0, colon));
        text.remove_prefix(colon + 1);
    }
    // Empty, or a text such as the game's title: the name of the file is the id.
    if (!IsIdText(text))
    {
        result.engine.clear();
        text = stem;
    }
    if (!IsIdText(text))
        return std::nullopt;
    result.id = StringUtil::ToLowerAscii(text);
    return result;
}

} // namespace RetroManager
