#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// The name a file gets on this computer when the name in the image is not plain here. The rule of what is plain is ExportNames::IsSafe
// (no separators, colon, control characters or `* ? " < > |`, no space or dot at the end), plus the Windows device names (CON, PRN,
// AUX, NUL, COM1 to COM9, LPT1 to LPT9, with or without an extension), which are not usable either. A plain name is returned as it is.
class ExtractNames
{
public:
    ExtractNames() = delete;

    // True when the name can be used as it is.
    [[nodiscard]] static bool IsPlain(std::string_view name);
    // Each unusable character becomes '_', a trailing space or dot becomes '_', a device name gets a '_' in front; "" becomes "_".
    [[nodiscard]] static std::string Safe(std::string_view name);
};

} // namespace RetroManager
