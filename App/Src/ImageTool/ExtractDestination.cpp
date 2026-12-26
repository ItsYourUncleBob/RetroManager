#include "ImageTool/ExtractDestination.h"

#include <format>
#include <system_error>

#include "ImageTool/ExtractNames.h"
#include "Path.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<std::vector<std::string>, Error> ExtractDestination::Parts(std::string_view sharePath, bool flat, int strip)
{
    std::vector<std::string> parts = SharePath::Split(sharePath);
    if (parts.empty())
        return std::unexpected(Error(std::format("'{}' is not a file", sharePath)));
    if (flat)
        return std::vector<std::string>{parts.back()};
    const std::size_t drop = static_cast<std::size_t>(strip);
    if (drop >= parts.size())
        return std::unexpected(Error(std::format("--strip {} leaves nothing of '{}'", strip, sharePath)));
    parts.erase(parts.begin(), parts.begin() + static_cast<std::ptrdiff_t>(drop));
    return parts;
}

std::filesystem::path ExtractDestination::Join(const std::filesystem::path& target, const std::vector<std::string>& parts, bool& renamed)
{
    renamed = false;
    std::filesystem::path result = target;
    for (const std::string& part : parts)
    {
        if (!ExtractNames::IsPlain(part))
            renamed = true;
        result /= GenericData::Path::FromUtf8(ExtractNames::Safe(part));
    }
    return result;
}

std::filesystem::path ExtractDestination::ForFileFunctions(const std::filesystem::path& path)
{
#ifdef _WIN32
    std::error_code ec;
    std::filesystem::path absolute = std::filesystem::absolute(path, ec);
    if (ec)
        return path;
    absolute = absolute.lexically_normal();
    const std::wstring text = absolute.native();
    if (text.size() <= 240)
        return path;
    if (text.starts_with(L"\\\\?\\"))
        return absolute;
    if (text.starts_with(L"\\\\"))
        return std::filesystem::path(L"\\\\?\\UNC\\" + text.substr(2));
    return std::filesystem::path(L"\\\\?\\" + text);
#else
    return path;
#endif
}

} // namespace RetroManager
