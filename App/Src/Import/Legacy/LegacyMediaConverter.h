#pragma once

#include <string>

#include "GDItem.h"
#include "Import/Legacy/LegacyContext.h"
#include "Import/Legacy/LegacyObject.h"

namespace RetroManager
{

// The media slots, sources and fallbacks of the old configuration and of the mixes (the classes that share `MediaFallback`'s properties), with the
// fallbacks below them. No instances.
class LegacyMediaConverter
{
public:
    LegacyMediaConverter() = delete;

    // Converts `old` and everything below it into a child of `parent`; the new object's id is recorded for the old id. Returns the new object, or
    // null when it was skipped (a shader class, or a place the new project does not accept it): the report says which.
    static GenericData::GDItem* Convert(LegacyContext& context, const LegacyObject& old, GenericData::GDItem& parent);

    // Reports `old` and everything below it as skipped for `reason`.
    static void SkipTree(LegacyContext& context, const LegacyObject& old, const std::string& reason);
};

} // namespace RetroManager
