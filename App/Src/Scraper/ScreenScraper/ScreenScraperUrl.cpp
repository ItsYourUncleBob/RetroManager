#include "Scraper/ScreenScraper/ScreenScraperUrl.h"

#include <array>
#include <cctype>

#include "StringUtil.h"

namespace RetroManager
{

namespace
{

constexpr std::array<std::string_view, 4> CredentialNames = {"devid", "devpassword", "ssid", "sspassword"};

bool IsNameChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool EndsValue(char c)
{
    return c == '&' || c == '"' || c == '\'' || c == '<' || c == '>' || std::isspace(static_cast<unsigned char>(c)) != 0;
}

// The position of the first credential parameter at or after from ("name=" not preceded by a name character), or npos.
std::size_t FindParameter(std::string_view lowerText, std::size_t from)
{
    std::size_t best = std::string_view::npos;
    for (std::string_view name : CredentialNames)
    {
        std::size_t at = from;
        while ((at = lowerText.find(name, at)) != std::string_view::npos)
        {
            const bool startsName = at == 0 || !IsNameChar(lowerText[at - 1]);
            const bool hasEquals = at + name.size() < lowerText.size() && lowerText[at + name.size()] == '=';
            if (startsName && hasEquals)
            {
                if (best == std::string_view::npos || at < best)
                    best = at;
                break;
            }
            ++at;
        }
    }
    return best;
}

} // namespace

bool ScreenScraperUrl::HasCredentialParameter(std::string_view text)
{
    const std::string lower = GenericData::StringUtil::ToLowerAscii(text);
    return FindParameter(lower, 0) != std::string_view::npos;
}

std::string ScreenScraperUrl::Redacted(std::string_view text)
{
    std::string result(text);
    // Each pass removes one parameter; the text is searched again from where it was removed.
    std::size_t from = 0;
    for (;;)
    {
        const std::string lower = GenericData::StringUtil::ToLowerAscii(result);
        const std::size_t start = FindParameter(lower, from);
        if (start == std::string::npos)
            break;
        std::size_t end = start;
        while (end < result.size() && !EndsValue(result[end]))
            ++end;
        // "&name=value" goes with its leading "&"; "?name=value&rest" goes with the "&" after it; "?name=value" alone with the "?".
        std::size_t eraseFrom = start;
        std::size_t eraseTo = end;
        if (start > 0 && result[start - 1] == '&')
            eraseFrom = start - 1;
        else if (start > 0 && result[start - 1] == '?')
        {
            if (eraseTo < result.size() && result[eraseTo] == '&')
                ++eraseTo;
            else
                eraseFrom = start - 1;
        }
        result.erase(eraseFrom, eraseTo - eraseFrom);
        from = eraseFrom;
    }
    return result;
}

std::string ScreenScraperUrl::Encode(std::string_view value, std::string_view extraSafe)
{
    static constexpr char Hex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size());
    for (const char c : value)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        const bool plain = (u < 0x80 && std::isalnum(u) != 0) || c == '-' || c == '.' || c == '_' || c == '~' ||
                           extraSafe.find(c) != std::string_view::npos;
        if (plain)
            out += c;
        else
        {
            out += '%';
            out += Hex[u >> 4];
            out += Hex[u & 15];
        }
    }
    return out;
}

void ScreenScraperUrl::AppendParameter(std::string& url, std::string_view name, std::string_view value, std::string_view extraSafe)
{
    url += url.find('?') == std::string::npos ? '?' : '&';
    url += name;
    url += '=';
    url += Encode(value, extraSafe);
}

} // namespace RetroManager
