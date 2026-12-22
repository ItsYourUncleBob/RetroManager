#include "GameLists/GameListValues.h"

#include <charconv>
#include <cmath>
#include <limits>

#include "StringUtil.h"

namespace RetroManager
{

using GenericData::StringUtil;

namespace
{

bool AllDigits(std::string_view text)
{
    if (text.empty())
        return false;
    for (const char c : text)
    {
        if (c < '0' || c > '9')
            return false;
    }
    return true;
}

int ToInt(std::string_view digits)
{
    int value = 0;
    std::from_chars(digits.data(), digits.data() + digits.size(), value);
    return value;
}

std::string Compose(int year, int month, int day, std::string_view time)
{
    if (year < 1 || month < 1 || month > 12 || day < 1 || day > 31)
        return {};
    std::string result(15, '0');
    result[0] = static_cast<char>('0' + year / 1000 % 10);
    result[1] = static_cast<char>('0' + year / 100 % 10);
    result[2] = static_cast<char>('0' + year / 10 % 10);
    result[3] = static_cast<char>('0' + year % 10);
    result[4] = static_cast<char>('0' + month / 10);
    result[5] = static_cast<char>('0' + month % 10);
    result[6] = static_cast<char>('0' + day / 10);
    result[7] = static_cast<char>('0' + day % 10);
    result[8] = 'T';
    for (std::size_t i = 0; i < 6; ++i)
        result[9 + i] = i < time.size() ? time[i] : '0';
    return result;
}

// "hhmmss" or "hhmm" (digits) with the range checked, or empty text when it is not a time.
std::string CleanTime(std::string_view time)
{
    std::string digits;
    for (const char c : time)
    {
        if (c != ':')
            digits += c;
    }
    if ((digits.size() != 6 && digits.size() != 4) || !AllDigits(digits))
        return {};
    if (ToInt(std::string_view(digits).substr(0, 2)) > 23 || ToInt(std::string_view(digits).substr(2, 2)) > 59)
        return {};
    if (digits.size() == 6 && ToInt(std::string_view(digits).substr(4, 2)) > 60)
        return {};
    return digits;
}

} // namespace

std::optional<bool> GameListValues::ParseBool(std::string_view text)
{
    const std::string value = StringUtil::ToLowerAscii(StringUtil::Trim(text));
    if (value.empty() || value == "false" || value == "0" || value == "no" || value == "off")
        return false;
    if (value == "true" || value == "1" || value == "yes" || value == "on")
        return true;
    return std::nullopt;
}

std::optional<std::int32_t> GameListValues::ParseInt(std::string_view text)
{
    std::string_view value = StringUtil::Trim(text);
    if (value.empty())
        return 0;
    if (value.front() == '+')
        value.remove_prefix(1);
    std::int64_t number = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (error != std::errc())
        return std::nullopt;
    if (end != value.data() + value.size())
    {
        // "12.0" and "12.7": a fraction is accepted and dropped; anything else is not a number.
        if (*end != '.' || !AllDigits(std::string_view(end + 1, value.data() + value.size())))
            return std::nullopt;
    }
    if (number < std::numeric_limits<std::int32_t>::min() || number > std::numeric_limits<std::int32_t>::max())
        return std::nullopt;
    return static_cast<std::int32_t>(number);
}

std::optional<float> GameListValues::ParseFloat(std::string_view text)
{
    std::string value(StringUtil::Trim(text));
    if (value.empty())
        return 0.0f;
    for (char& c : value)
    {
        if (c == ',')
            c = '.';
    }
    std::string_view view = value;
    if (view.front() == '+')
        view.remove_prefix(1);
    double number = 0;
    const auto [end, error] = std::from_chars(view.data(), view.data() + view.size(), number);
    if (error != std::errc() || end != view.data() + view.size() || !std::isfinite(number))
        return std::nullopt;
    return static_cast<float>(number);
}

std::string GameListValues::NormalizeDate(std::string_view text)
{
    const std::string_view value = StringUtil::Trim(text);
    const std::size_t t = value.find('T');
    const std::string_view date = value.substr(0, t);
    const std::string_view timePart = t == std::string_view::npos ? std::string_view() : value.substr(t + 1);
    std::string time;
    if (t != std::string_view::npos)
    {
        time = CleanTime(timePart);
        if (time.empty())
            return {};
    }

    if (AllDigits(date) && date.size() == 8)
        return Compose(ToInt(date.substr(0, 4)), ToInt(date.substr(4, 2)), ToInt(date.substr(6, 2)), time);
    if (AllDigits(date) && date.size() == 4 && t == std::string_view::npos)
        return Compose(ToInt(date), 1, 1, {});
    if (date.size() == 10 && date[4] == '-' && date[7] == '-' && AllDigits(date.substr(0, 4)) && AllDigits(date.substr(5, 2)) && AllDigits(date.substr(8, 2)))
        return Compose(ToInt(date.substr(0, 4)), ToInt(date.substr(5, 2)), ToInt(date.substr(8, 2)), time);
    if (t == std::string_view::npos && date.size() == 10 && date[2] == '/' && date[5] == '/' && AllDigits(date.substr(0, 2)) && AllDigits(date.substr(3, 2)) &&
        AllDigits(date.substr(6, 4)))
        return Compose(ToInt(date.substr(6, 4)), ToInt(date.substr(3, 2)), ToInt(date.substr(0, 2)), {});
    if (t == std::string_view::npos && date.size() == 7 && date[2] == '/' && AllDigits(date.substr(0, 2)) && AllDigits(date.substr(3, 4)))
        return Compose(ToInt(date.substr(3, 4)), ToInt(date.substr(0, 2)), 1, {});
    return {};
}

} // namespace RetroManager
