#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Import/GameFileDecision.h"
#include "Import/GameFileFacts.h"

namespace RetroManager
{

// Tells games from additional files (BIOS and device sets, discs of a playlist, tracks, companion files, documents). Pure: it decides from
// the facts given, no I/O. The checks are asked in a fixed order and the first answer counts (Docs/Design/Import.md, "Games and
// additional files").
class GameFileClassifier
{
public:
    GameFileClassifier() = delete;

    [[nodiscard]] static GameFileDecision Classify(const GameFileFacts& facts);

    // The text of a reason, as the import summary writes it.
    [[nodiscard]] static std::string_view ReasonText(GameFileReason reason);

    // True when the last extension of `path` is a document, picture, video or save file type and is not one of `systemExtensions`
    // (lower case, with the dot). Any other type, known or not, is false.
    [[nodiscard]] static bool IsNonGameFileType(std::string_view path, const std::vector<std::string>& systemExtensions);
};

} // namespace RetroManager
