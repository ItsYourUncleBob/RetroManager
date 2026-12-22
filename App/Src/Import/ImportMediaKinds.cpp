#include "Import/ImportMediaKinds.h"

#include <array>

namespace RetroManager
{

namespace
{

constexpr std::array<std::string_view, ImportMediaKinds::Count> Tags{{"image", "thumbnail", "marquee", "fanart", "boxback", "bezel", "map", "mix",
                                                                       "titleshot", "wheel", "magazine", "cartridge", "boxart", "video", "manual"}};

std::array<std::string, ImportMediaKinds::Count> MakeNames(std::string_view prefix)
{
    std::array<std::string, ImportMediaKinds::Count> names;
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        names[i] = std::string(prefix) + static_cast<char>(Tags[i][0] - 'a' + 'A') + std::string(Tags[i].substr(1)) + "Path";
    }
    return names;
}

} // namespace

std::string_view ImportMediaKinds::Tag(std::size_t index)
{
    return Tags.at(index);
}

std::optional<std::size_t> ImportMediaKinds::IndexForTag(std::string_view lowerCaseTag)
{
    for (std::size_t i = 0; i < Tags.size(); ++i)
    {
        if (Tags[i] == lowerCaseTag)
            return i;
    }
    return std::nullopt;
}

const std::string& ImportMediaKinds::PathProperty(std::size_t index)
{
    static const std::array<std::string, Count> s_names = MakeNames("");
    return s_names.at(index);
}

const std::string& ImportMediaKinds::SourceProperty(std::size_t index)
{
    static const std::array<std::string, Count> s_names = MakeNames("SourceFor");
    return s_names.at(index);
}

} // namespace RetroManager
