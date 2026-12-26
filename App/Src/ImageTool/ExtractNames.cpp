#include "ImageTool/ExtractNames.h"

#include "Browser/ExportNames.h"
#include "StringUtil.h"

namespace RetroManager
{

namespace
{

bool IsDeviceName(std::string_view name)
{
    const std::size_t dot = name.find('.');
    const std::string stem = GenericData::StringUtil::ToUpperAscii(name.substr(0, dot));
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL")
        return true;
    return stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3] >= '1' && stem[3] <= '9';
}

} // namespace

bool ExtractNames::IsPlain(std::string_view name)
{
    return ExportNames::IsSafe(name) && !IsDeviceName(name);
}

std::string ExtractNames::Safe(std::string_view name)
{
    if (IsPlain(name))
        return std::string(name);
    if (name == "." || name == "..")
        return "_";
    std::string result;
    for (const char c : name)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        const bool bad = u < 0x20 || u == 0x7F || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|';
        result += bad ? '_' : c;
    }
    while (!result.empty() && (result.back() == ' ' || result.back() == '.'))
        result.back() = '_';
    if (result.empty() || result == "." || result == "..")
        return "_";
    if (IsDeviceName(result))
        result.insert(result.begin(), '_');
    return result;
}

} // namespace RetroManager
