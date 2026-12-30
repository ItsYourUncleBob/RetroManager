#pragma once

#include <string>
#include <vector>

#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyObject.h"

namespace RetroManager
{

// The conversion of what is around the games: the new project itself, its sources, its destinations, its folders; and the end of the conversion,
// when the references that had to wait are set and the project becomes the root of the document. No instances.
class LegacyProjectConverter
{
public:
    LegacyProjectConverter() = delete;

    // A new project named `name` in a new document, with the fixed containers (the way File > New makes one).
    static void Create(LegacyContext& context, const std::string& name);
    // The BatoceraImageRef / BatoceraShareRef objects as sources, in order.
    static void AddSources(LegacyContext& context, const std::vector<LegacyObject>& sources);
    // The folders of the old tools that were output folders become destinations. Paths may be empty.
    static void AddDestinations(LegacyContext& context, const std::string& scraperOutput, const std::string& targetRoms);
    // The Pixelcade folder and the scrape cache folder.
    static void Folders(LegacyContext& context, const std::string& pixelcadeFolder, const std::string& scrapeCacheRoot, bool hasScraperProject);
    // Sets the references that waited, then makes the project the root of the document.
    static void Finish(LegacyContext& context);

    // The root a destination of an old output folder gets: the parent when the folder is named `roms`, else the path as written. Empty for an empty
    // path. `isRoms` tells which of the two it was.
    [[nodiscard]] static std::string DestinationRoot(const std::string& path, bool& isRoms);
};

} // namespace RetroManager
