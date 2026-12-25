#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace RetroManager
{

// One record of a LaunchBox data file: the element below the root (<Game>, <GameAlternateName>, <File>) and those of its child elements
// that the reader's sink asked for, as name and text.
struct LaunchBoxRecord
{
    std::string type;
    std::vector<std::pair<std::string, std::string>> fields;

    // The text of the first field with this name, or an empty text.
    const std::string& Field(std::string_view name) const
    {
        static const std::string none;
        for (const auto& [fieldName, text] : fields)
        {
            if (fieldName == name)
                return text;
        }
        return none;
    }
};

} // namespace RetroManager
