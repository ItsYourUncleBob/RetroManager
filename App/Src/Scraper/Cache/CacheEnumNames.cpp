#include "Scraper/Cache/CacheEnumNames.h"

#include <format>

#include "Data/RetroEnums.h"
#include "EnumTypeHandler.h"
#include "GDClassRegistry.h"

namespace RetroManager
{

namespace
{

std::string NameIn(const char* enumName, std::int32_t value)
{
    const auto* handler = dynamic_cast<const GenericData::EnumTypeHandler*>(&GenericData::GDClassRegistry::EnumHandler(enumName));
    if (handler != nullptr)
        for (const GenericData::EnumEntry& entry : handler->Entries())
            if (entry.value == value)
                return entry.name;
    return std::format("#{}", value);
}

} // namespace

std::string CacheEnumNames::GameMediaType(std::int32_t value)
{
    return NameIn("GameImageMediaType", value);
}

std::string CacheEnumNames::SystemMediaType(std::int32_t value)
{
    return NameIn("SystemImageMediaType", value);
}

std::string CacheEnumNames::Source(std::int32_t value)
{
    return NameIn("MediaSource", value);
}

} // namespace RetroManager
