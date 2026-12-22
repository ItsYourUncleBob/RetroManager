#pragma once

#include <string_view>

namespace RetroManager
{

// Whether a name from a disk image may be used as a file name on this computer. An ext4 name can hold characters (a backslash, a colon,
// control characters) that mean something else in a Windows path, so the exporter writes only names that are plain on every platform.
class ExportNames
{
public:
    ExportNames() = delete;

    // False for "", ".", "..", names with a path separator, a colon, control characters, or any of `* ? " < > |`, and for names that end
    // with a space or a dot.
    [[nodiscard]] static bool IsSafe(std::string_view name);
};

} // namespace RetroManager
