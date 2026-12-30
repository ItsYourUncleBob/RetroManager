#pragma once

#include <string_view>

namespace RetroManager
{

// What the importer does with a property of a class of the old tools.
enum class LegacyPropertyUse
{
    // The value goes into the new project.
    Carried,
    // The old tool had the property and the new model has no home for it; counted in the report with the reason.
    Skipped,
    // Not a property of the old class as this version knows it.
    Unknown,
    // The old data editor's own bookkeeping (ids, dates, dirty counters): ignored without a word.
    Housekeeping
};

struct LegacyPropertyInfo
{
    LegacyPropertyUse use = LegacyPropertyUse::Unknown;
    // Why a skipped property is skipped.
    std::string_view reason;
};

// The classes and properties of the old project files, written from the old data classes (BatoceraData.h, ConfigData.h, MixData.h, RetroScraperMedia.h
// ...). It decides what counts as unknown; it is also the list `Docs/Design/LegacyImport.md` is checked against. No instances.
class LegacySchema
{
public:
    LegacySchema() = delete;

    // True for a class of either old tool (a class the importer reads or skips on purpose).
    [[nodiscard]] static bool IsKnownClass(std::string_view type);
    // The reason a whole class is skipped (the shader classes), or empty.
    [[nodiscard]] static std::string_view SkippedClassReason(std::string_view type);
    [[nodiscard]] static LegacyPropertyInfo Classify(std::string_view type, std::string_view property);
    // The keys of an object that are its structure, not its properties: `$type`, `GDEName`, `objectName`, `UniqueId`, `Children`, `Components`.
    [[nodiscard]] static bool IsStructure(std::string_view key);
};

} // namespace RetroManager
