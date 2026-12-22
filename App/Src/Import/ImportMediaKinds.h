#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace RetroManager
{

// The fifteen standard media tags of a gamelist (the old BatoceraMediaKinds table) and the RetroGame properties they fill. A tag that is
// not here is a custom one and lives in CustomMediaPaths.
class ImportMediaKinds
{
public:
    ImportMediaKinds() = delete;

    static constexpr std::size_t Count = 15;

    // The lower-case tag ("image", "thumbnail", ...).
    [[nodiscard]] static std::string_view Tag(std::size_t index);
    // The index of a lower-case tag, or nothing for a custom tag.
    [[nodiscard]] static std::optional<std::size_t> IndexForTag(std::string_view lowerCaseTag);
    // "ImagePath" and "SourceForImagePath".
    [[nodiscard]] static const std::string& PathProperty(std::size_t index);
    [[nodiscard]] static const std::string& SourceProperty(std::size_t index);
};

} // namespace RetroManager
