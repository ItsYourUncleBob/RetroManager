#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Import/Legacy/LegacyBatoceraProject.h"
#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyMergedSystem.h"

namespace RetroManager
{

// The conversion of the systems and games of a `.batoceraproj`. No instances.
class LegacyGamesConverter
{
public:
    LegacyGamesConverter() = delete;

    // Groups the old systems by the system-table id (a system the table does not know is reported and left out with its games; two objects of one id
    // are merged). The result points into `project`, which must outlive it.
    [[nodiscard]] static std::vector<LegacyMergedSystem> Group(LegacyContext& context, LegacyBatoceraProject& project);
    // Creates the RetroSystem and its games; the scraper games are matched against what this makes.
    static void ConvertSystem(LegacyContext& context, const LegacyMergedSystem& merged);

    // A ROM path as the matching compares it: backslashes as `/`, a leading `./` removed.
    [[nodiscard]] static std::string RomKey(std::string_view romPath);
    // "./" added to a relative path that has no leading "./"; an absolute path, a drive path and "./" or "../" stay as they are.
    [[nodiscard]] static std::string MediaPath(std::string_view path);
    // The system-table entry for an old system name (exact id, then lower case); null when the table has none.
    [[nodiscard]] static const RetroSystemInfo* FindSystem(const RetroSystemTable& table, std::string_view name);
};

} // namespace RetroManager
