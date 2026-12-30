#include "Import/Legacy/LegacyObject.h"

namespace RetroManager
{

const GenericData::JsonValue* LegacyObject::Find(std::string_view key) const
{
    for (const GenericData::JsonValue::Member& member : properties)
    {
        if (member.first == key)
            return &member.second;
    }
    return nullptr;
}

} // namespace RetroManager
