#include "Scraper/Media/MediaKinds.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace RetroManager
{

namespace
{

constexpr std::array<std::string_view, 6> VideoExtensions{"mp4", "m4v", "mov", "webm", "mkv", "avi"};
constexpr std::array<std::string_view, 1> DocumentExtensions{"pdf"};

std::string Lower(std::string_view text)
{
    std::string result;
    result.reserve(text.size());
    for (const char c : text)
        result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return result;
}

std::string_view WithoutDot(std::string_view extension)
{
    return !extension.empty() && extension.front() == '.' ? extension.substr(1) : extension;
}

} // namespace

MediaKind MediaKinds::Of(GameImageMediaType type)
{
    switch (type)
    {
    case GameImageMediaType::Video:
    case GameImageMediaType::VideoNormalized:
        return MediaKind::Video;
    case GameImageMediaType::Manual:
        return MediaKind::Document;
    default:
        return MediaKind::Picture;
    }
}

MediaKind MediaKinds::OfExtension(std::string_view extension)
{
    const std::string lower = Lower(WithoutDot(extension));
    if (std::ranges::find(VideoExtensions, std::string_view(lower)) != VideoExtensions.end())
        return MediaKind::Video;
    if (std::ranges::find(DocumentExtensions, std::string_view(lower)) != DocumentExtensions.end())
        return MediaKind::Document;
    return MediaKind::Picture;
}

MediaKind MediaKinds::OfFile(const std::filesystem::path& file)
{
    return OfExtension(file.extension().string());
}

std::vector<std::string_view> MediaKinds::Extensions(GameImageMediaType type)
{
    switch (Of(type))
    {
    case MediaKind::Video:
        return std::vector<std::string_view>(VideoExtensions.begin(), VideoExtensions.end());
    case MediaKind::Document:
        return std::vector<std::string_view>(DocumentExtensions.begin(), DocumentExtensions.end());
    case MediaKind::Picture:
        break;
    }
    return {};
}

std::string_view MediaKinds::DefaultExtension(GameImageMediaType type)
{
    switch (Of(type))
    {
    case MediaKind::Video:
        return "mp4";
    case MediaKind::Document:
        return "pdf";
    case MediaKind::Picture:
        break;
    }
    return "png";
}

bool MediaKinds::AllowsExtension(GameImageMediaType type, std::string_view extension)
{
    if (IsPicture(type))
        return true;
    const std::string lower = Lower(WithoutDot(extension));
    const std::vector<std::string_view> allowed = Extensions(type);
    return std::ranges::find(allowed, std::string_view(lower)) != allowed.end();
}

std::string_view MediaKinds::DefaultTag(GameImageMediaType type)
{
    switch (Of(type))
    {
    case MediaKind::Video:
        return "video";
    case MediaKind::Document:
        return "manual";
    case MediaKind::Picture:
        break;
    }
    return {};
}

ImageSource MediaKinds::EffectiveSource(GameImageMediaType type, ImageSource source)
{
    return IsPicture(type) ? source : ImageSource::ScreenScraperOnly;
}

std::string_view MediaKinds::KindName(MediaKind kind)
{
    switch (kind)
    {
    case MediaKind::Video:
        return "Video";
    case MediaKind::Document:
        return "Manual";
    case MediaKind::Picture:
        break;
    }
    return "Picture";
}

std::string_view MediaKinds::IconName(MediaKind kind)
{
    switch (kind)
    {
    case MediaKind::Video:
        return "retro_video";
    case MediaKind::Document:
        return "retro_manual";
    case MediaKind::Picture:
        break;
    }
    return {};
}

std::string MediaKinds::ExtensionText(const std::filesystem::path& file)
{
    std::string text(WithoutDot(file.extension().string()));
    for (char& c : text)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

} // namespace RetroManager
