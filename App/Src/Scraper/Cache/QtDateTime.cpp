#include "Scraper/Cache/QtDateTime.h"

#include <chrono>
#include <ctime>
#include <format>

namespace RetroManager
{

namespace
{

// The Julian day number of 1970-01-01.
constexpr std::int64_t JulianDayOfUnixEpoch = 2440588;

// Civil date from a Julian day number (proleptic Gregorian, the algorithm of Howard Hinnant's days_from_civil, inverted).
void CivilFromJulianDay(std::int64_t julianDay, std::int64_t& year, unsigned& month, unsigned& day)
{
    const std::int64_t z = julianDay - JulianDayOfUnixEpoch + 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned dayOfEra = static_cast<unsigned>(z - era * 146097);
    const unsigned yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const std::int64_t y = static_cast<std::int64_t>(yearOfEra) + era * 400;
    const unsigned dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const unsigned mp = (5 * dayOfYear + 2) / 153;
    day = dayOfYear - (153 * mp + 2) / 5 + 1;
    month = mp < 10 ? mp + 3 : mp - 9;
    year = y + (month <= 2 ? 1 : 0);
}

std::int64_t JulianDayFromCivil(std::int64_t year, unsigned month, unsigned day)
{
    year -= month <= 2 ? 1 : 0;
    const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yearOfEra = static_cast<unsigned>(year - era * 400);
    const unsigned dayOfYear = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
    const unsigned dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + static_cast<std::int64_t>(dayOfEra) - 719468 + JulianDayOfUnixEpoch;
}

} // namespace

std::string QtDateTime::ToString() const
{
    if (!IsValid())
        return "invalid";
    std::int64_t year = 0;
    unsigned month = 0;
    unsigned day = 0;
    CivilFromJulianDay(julianDay, year, month, day);
    const std::uint32_t hours = milliseconds / 3600000u;
    const std::uint32_t minutes = milliseconds / 60000u % 60u;
    const std::uint32_t seconds = milliseconds / 1000u % 60u;
    const std::uint32_t millis = milliseconds % 1000u;
    std::string text = std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}", year, month, day, hours, minutes, seconds, millis);
    if (spec == SpecUtc)
        text += 'Z';
    else if (spec == SpecOffset)
    {
        const std::int32_t absolute = offsetSeconds < 0 ? -offsetSeconds : offsetSeconds;
        text += std::format("{}{:02}:{:02}", offsetSeconds < 0 ? '-' : '+', absolute / 3600, absolute / 60 % 60);
    }
    return text;
}

QtDateTime QtDateTime::NowLocal()
{
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    QtDateTime result;
    result.julianDay = JulianDayFromCivil(local.tm_year + 1900, static_cast<unsigned>(local.tm_mon + 1), static_cast<unsigned>(local.tm_mday));
    result.milliseconds = static_cast<std::uint32_t>(((local.tm_hour * 60 + local.tm_min) * 60 + local.tm_sec) * 1000);
    result.spec = SpecLocal;
    return result;
}

} // namespace RetroManager
