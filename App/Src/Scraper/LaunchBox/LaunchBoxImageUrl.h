#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// The address of a LaunchBox image: the image host and the file name of the record. No folders, no platform, no credentials.
class LaunchBoxImageUrl
{
public:
    LaunchBoxImageUrl() = delete;

    // "https://images.launchbox-app.com/" and the file name, as the old tool built it. The file names of the dump are a GUID and an
    // extension (letters, digits and '-' '.'), which stay as they are; any other byte is written as %XX so that a name with a space or a '?' cannot
    // change the address.
    [[nodiscard]] static std::string Build(std::string_view fileName);
};

} // namespace RetroManager
