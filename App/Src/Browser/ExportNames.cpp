#include "Browser/ExportNames.h"

namespace RetroManager
{

bool ExportNames::IsSafe(std::string_view name)
{
    if (name.empty() || name == "." || name == "..")
        return false;
    if (name.back() == ' ' || name.back() == '.')
        return false;
    for (const char c : name)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F)
            return false;
        switch (c)
        {
        case '/': case '\\': case ':': case '*': case '?': case '"': case '<': case '>': case '|': return false;
        default: break;
        }
    }
    return true;
}

} // namespace RetroManager
