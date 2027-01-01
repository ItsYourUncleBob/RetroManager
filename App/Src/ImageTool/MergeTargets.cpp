#include "ImageTool/MergeTargets.h"

#include <format>
#include <system_error>

#include "ImageTool/ExtractNames.h"
#include "Path.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

std::string Resolved(const std::filesystem::path& path)
{
    std::error_code code;
    std::filesystem::path result = std::filesystem::weakly_canonical(std::filesystem::absolute(path, code), code);
    if (code)
        result = std::filesystem::absolute(path, code).lexically_normal();
    std::string text = StringUtil::ToLowerAscii(GenericData::Path::ToUtf8(result));
    while (text.ends_with('/'))
        text.pop_back();
    return text;
}

// `path` as seen from the folder `from`.
std::string RelativeTo(std::string_view path, std::string_view from)
{
    const std::vector<std::string> parts = SharePath::Split(path);
    const std::vector<std::string> base = SharePath::Split(from);
    std::size_t common = 0;
    while (common < base.size() && common < parts.size() && base[common] == parts[common])
        ++common;
    std::string result;
    for (std::size_t i = common; i < base.size(); ++i)
        result += "../";
    for (std::size_t i = common; i < parts.size(); ++i)
        result += (i == common ? "" : "/") + parts[i];
    return result;
}

} // namespace

bool MergeTargets::IsSafe(std::string_view target, std::string_view system)
{
    const std::string prefix = std::format("/roms/{}/", system);
    if (system.empty() || !target.starts_with(prefix) || !StringUtil::IsValidUtf8(target))
        return false;
    for (const std::string_view part : StringUtil::Split(target.substr(1), '/', true))
    {
        // Windows also takes "CON .txt" for the device.
        const std::string_view stem = part.substr(0, part.find('.'));
        if (!ExtractNames::IsPlain(part) || !ExtractNames::IsPlain(StringUtil::TrimEnd(stem).empty() ? part : StringUtil::TrimEnd(stem)))
            return false;
    }
    return true;
}

std::expected<std::vector<std::string>, Error> MergeTargets::For(const MergeUnit& unit, std::string_view rootTarget, std::string_view system)
{
    if (!IsSafe(rootTarget, system))
        return std::unexpected(Error(std::format("the target '{}' is not a safe path inside roms/{}", rootTarget, system)));
    std::vector<std::string> targets;
    targets.reserve(unit.files.size());
    for (const MergeUnitFile& file : unit.files)
    {
        std::string target;
        if (file.path == unit.root)
            target = rootTarget;
        else if (unit.folder)
            target = std::string(rootTarget) + file.path.substr(unit.root.size());
        else
            target = SharePath::Join(SharePath::Parent(rootTarget), RelativeTo(file.path, SharePath::Parent(unit.root)));
        if (!IsSafe(target, system))
            return std::unexpected(Error(std::format("'{}' would go to '{}', which is not a safe path inside roms/{}", file.path, target, system)));
        targets.push_back(std::move(target));
    }
    return targets;
}

std::filesystem::path MergeTargets::Local(const std::filesystem::path& collection, std::string_view target)
{
    std::filesystem::path path = collection;
    for (const std::string& part : SharePath::Split(target))
        path /= GenericData::Path::FromUtf8(part);
    return path;
}

bool MergeTargets::IsInside(const std::filesystem::path& path, const std::filesystem::path& folder)
{
    const std::string inner = Resolved(path);
    const std::string outer = Resolved(folder);
    return inner == outer || inner.starts_with(outer + "/");
}

} // namespace RetroManager
