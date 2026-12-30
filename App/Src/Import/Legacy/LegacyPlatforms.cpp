#include "Import/Legacy/LegacyPlatforms.h"

#include <array>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::JsonValue;
using GenericData::StringUtil;

namespace
{

constexpr std::array<std::string_view, LegacyPlatforms::Count> Names{{
    "Unknown", "3ds", "Atari2600", "Atari5200", "Atari7800", "C64", "Daphne", "Dreamcast", "Jaguar", "Mame", "Megadrive", "Model2", "Model3", "Naomi",
    "Naomi2", "Neogeo", "Neogeocd", "Nes", "Ps2", "Psx", "Saturn", "Snes", "Switch", "Gba", "3do", "Amiga1200", "AtariSt", "Colecovision", "Fbneo",
    "GameCube", "Intellivision", "N64", "Scummvm", "Amiga500", "AmigaCd32", "Apple2", "Apple2Gs", "Atari800", "C128", "MasterSystem"}};

} // namespace

std::string_view LegacyPlatforms::Name(int number)
{
    return number >= 0 && number < Count ? Names[static_cast<std::size_t>(number)] : std::string_view();
}

std::optional<int> LegacyPlatforms::NumberOfName(std::string_view name)
{
    std::string_view text = StringUtil::Trim(name);
    if (text.size() > 1 && text[0] == 'k' && (std::isupper(static_cast<unsigned char>(text[1])) || std::isdigit(static_cast<unsigned char>(text[1]))))
        text.remove_prefix(1);
    for (int i = 0; i < Count; ++i)
    {
        if (StringUtil::EqualsIgnoreCase(Names[static_cast<std::size_t>(i)], text))
            return i;
    }
    return std::nullopt;
}

std::optional<int> LegacyPlatforms::Number(const JsonValue* value)
{
    if (value == nullptr)
        return std::nullopt;
    if (value->IsNumber())
    {
        const std::optional<std::int64_t> number = value->ToInt64();
        if (number && *number >= 0 && *number < Count)
            return static_cast<int>(*number);
        return std::nullopt;
    }
    if (value->IsString())
        return NumberOfName(value->AsString());
    return std::nullopt;
}

} // namespace RetroManager
