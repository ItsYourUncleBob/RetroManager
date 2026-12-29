#include "Views/RetroMediaFileLook.h"

#include "Browser/BrowserFormat.h"

namespace RetroManager
{

std::string RetroMediaFileLook::Detail(const std::filesystem::path& file)
{
    if (file.empty())
        return {};
    std::string text = MediaKinds::ExtensionText(file);
    std::error_code code;
    const std::uintmax_t size = std::filesystem::file_size(file, code);
    if (!code)
        text += (text.empty() ? "" : ", ") + BrowserFormat::Size(size);
    return text;
}

void RetroMediaFileLook::Apply(RetroMediaCellLook& look, MediaKind kind, const std::filesystem::path& file)
{
    look.file.clear();
    look.kindIcon = std::string(MediaKinds::IconName(kind));
    look.placeholder = "No " + std::string(MediaKinds::KindName(kind));
    look.kindText = file.empty() ? std::string() : MediaKinds::ExtensionText(file);
}

} // namespace RetroManager