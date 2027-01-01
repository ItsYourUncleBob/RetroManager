#include "Systems/EmbeddedSystemTable.h"

namespace RetroManager
{

namespace
{

constexpr unsigned char Bytes[] = {
#include "EmbeddedSystems.inc"
};

} // namespace

std::string_view EmbeddedSystemTable::Text()
{
    std::string_view text(reinterpret_cast<const char*>(Bytes), sizeof(Bytes));
    // As FileUtil::ReadTextFile: without a byte order mark.
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    return text;
}

std::expected<RetroSystemTable, GenericData::Error> EmbeddedSystemTable::Load()
{
    return RetroSystemTable::LoadText(Text());
}

} // namespace RetroManager
