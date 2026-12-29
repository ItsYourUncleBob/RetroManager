#include "Scraper/Metadata/MetadataDate.h"

#include <charconv>
#include <format>

namespace RetroManager
{

namespace
{

bool IsSeparator(char c)
{
    return c == '-' || c == '/' || c == '.';
}

// Digits at `pos` up to `count` of them (at least `least`), advancing pos; false when there are fewer than `least`.
bool Number(std::string_view text, std::size_t& pos, std::size_t least, std::size_t most, int& value)
{
    std::size_t length = 0;
    while (pos + length < text.size() && length < most && text[pos + length] >= '0' && text[pos + length] <= '9')
        ++length;
    if (length < least)
        return false;
    std::from_chars(text.data() + pos, text.data() + pos + length, value);
    pos += length;
    return true;
}

bool IsLeap(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int DaysIn(int year, int month)
{
    static constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && IsLeap(year) ? 29 : days[month - 1];
}

} // namespace

std::optional<std::string> MetadataDate::ToGameListForm(std::string_view text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
        text.remove_prefix(1);
    std::size_t pos = 0;
    int year = 0;
    int month = 1;
    int day = 1;
    if (!Number(text, pos, 4, 4, year) || year < 1950 || year > 2100)
        return std::nullopt;
    if (pos < text.size() && IsSeparator(text[pos]))
    {
        ++pos;
        if (!Number(text, pos, 1, 2, month) || month < 1 || month > 12)
            return std::nullopt;
        if (pos < text.size() && IsSeparator(text[pos]))
        {
            ++pos;
            if (!Number(text, pos, 1, 2, day) || day < 1 || day > DaysIn(year, month))
                return std::nullopt;
        }
    }
    // What follows the date may only be a time ("T00:00:00-07:00" or " 00:00:00"), which is ignored.
    if (pos < text.size() && ((text[pos] != 'T' && text[pos] != ' ') || pos + 1 >= text.size() || text[pos + 1] < '0' || text[pos + 1] > '9'))
        return std::nullopt;
    return std::format("{:04}{:02}{:02}T000000", year, month, day);
}

} // namespace RetroManager
