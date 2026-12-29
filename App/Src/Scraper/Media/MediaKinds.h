#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// What sort of file a game medium is. Every place that used to assume "a medium is a picture" asks this instead of testing media types one by
// one: a Picture is decoded (thumbnails, sizes, mixes, dimension matching, classification); a Video or a Document (a manual) is a file that
// is stored, checked by its first bytes, copied by the export and opened by the system's own program, and never decoded. Pure functions over
// fixed tables. No instances.
enum class MediaKind
{
    Picture,
    Video,
    Document
};

class MediaKinds
{
public:
    MediaKinds() = delete;

    [[nodiscard]] static MediaKind Of(GameImageMediaType type);
    [[nodiscard]] static bool IsPicture(GameImageMediaType type) { return Of(type) == MediaKind::Picture; }
    // A Video or a Document: a file that is not decoded.
    [[nodiscard]] static bool IsFile(GameImageMediaType type) { return Of(type) != MediaKind::Picture; }

    // The kind of a file by its extension (lower or upper case, with or without the dot): a video or manual extension gives that kind,
    // anything else is taken for a picture.
    [[nodiscard]] static MediaKind OfExtension(std::string_view extension);
    [[nodiscard]] static MediaKind OfFile(const std::filesystem::path& file);

    // The extensions (lower case, no dot) a file of the type may have; empty for a picture (the decoder decides what it can read).
    [[nodiscard]] static std::vector<std::string_view> Extensions(GameImageMediaType type);
    // The extension a stored file gets when the source names none ("mp4", "pdf"); "png" for a picture.
    [[nodiscard]] static std::string_view DefaultExtension(GameImageMediaType type);
    // True when the extension is one a file of the type may have (any extension suits a picture).
    [[nodiscard]] static bool AllowsExtension(GameImageMediaType type, std::string_view extension);

    // The gamelist.xml tag the type is published under by default ("video", "manual"); empty for a picture, whose tag the user chooses.
    [[nodiscard]] static std::string_view DefaultTag(GameImageMediaType type);

    // The only source that supplies these types is ScreenScraper: whatever a slot's source says, a file type is asked of ScreenScraper alone.
    [[nodiscard]] static ImageSource EffectiveSource(GameImageMediaType type, ImageSource source);

    // The words the program shows: "Video", "Manual"; "Picture" for a picture.
    [[nodiscard]] static std::string_view KindName(MediaKind kind);
    // The icon (by name, drawn by the icon mechanism of the application) of the kind; empty for a picture.
    [[nodiscard]] static std::string_view IconName(MediaKind kind);

    // "MP4" for "mp4" (upper case, no dot).
    [[nodiscard]] static std::string ExtensionText(const std::filesystem::path& file);
};

} // namespace RetroManager
