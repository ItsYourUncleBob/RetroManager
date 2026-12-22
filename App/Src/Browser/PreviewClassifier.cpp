#include "Browser/PreviewClassifier.h"

#include <algorithm>
#include <array>
#include <string>

#include "StringUtil.h"

namespace RetroManager
{

namespace
{

constexpr std::array<std::string_view, 6> ImageExtensions = {"png", "jpg", "jpeg", "bmp", "gif", "tga"};
constexpr std::array<std::string_view, 14> TextExtensions = {"xml", "txt", "cfg", "conf", "ini", "json", "nfo", "m3u", "cue", "md", "log", "csv", "lst", "sh"};

} // namespace

PreviewKind PreviewClassifier::Classify(std::string_view fileName)
{
    const std::size_t dot = fileName.rfind('.');
    if (dot == std::string_view::npos || dot + 1 >= fileName.size())
        return PreviewKind::Other;
    const std::string extension = GenericData::StringUtil::ToLowerAscii(fileName.substr(dot + 1));
    if (std::ranges::find(ImageExtensions, extension) != ImageExtensions.end())
        return PreviewKind::Image;
    if (std::ranges::find(TextExtensions, extension) != TextExtensions.end())
        return PreviewKind::Text;
    return PreviewKind::Other;
}

} // namespace RetroManager
