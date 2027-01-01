#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "Sources/FileSource.h"

namespace RetroManager
{

// Which ScummVM game a start file (.scummvm, .svm) starts. The file holds "engine:id" or "id"; one that is empty or
// holds other text, such as a title, is named by the id.
struct MergeScummVmId
{
    // Lower case; engine is empty when the file does not say.
    std::string engine;
    std::string id;

    [[nodiscard]] static bool IsStartFile(std::string_view path);
    // Nothing for another file type, a large or unreadable file, or one that gives no id.
    [[nodiscard]] static std::optional<MergeScummVmId> Read(const FileSource& source, const std::string& path);
};

} // namespace RetroManager
