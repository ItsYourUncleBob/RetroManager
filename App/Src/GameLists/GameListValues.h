#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace RetroManager
{

// Reading the text values of a gamelist (tolerant), and the date formats found in old data.
class GameListValues
{
public:
    GameListValues() = delete;

    // True for "true", "1", "yes", "on"; false for "false", "0", "no", "off" and empty text (any case, spaces ignored). Anything
    // else is an empty optional.
    [[nodiscard]] static std::optional<bool> ParseBool(std::string_view text);
    // A whole number ("12", " 12 ", "+3", "12.0" is 12); empty text is 0; anything else, or a value outside 32 bits, is empty.
    [[nodiscard]] static std::optional<std::int32_t> ParseInt(std::string_view text);
    // A number with '.' or ',' as the decimal mark; empty text is 0; anything else is empty.
    [[nodiscard]] static std::optional<float> ParseFloat(std::string_view text);

    // The release date or last-played date in the form the project keeps, "yyyyMMddThhmmss", for the formats found in real
    // gamelists: "yyyyMMddThhmmss", "yyyyMMddThhmm", "yyyyMMdd", "yyyy-MM-dd", "yyyy-MM-ddThh:mm:ss", "dd/MM/yyyy" (day first),
    // "MM/yyyy" and "yyyy" (the missing parts become 01 and 000000). Empty when the text is none of these ("199?", "unknown").
    [[nodiscard]] static std::string NormalizeDate(std::string_view text);
};

} // namespace RetroManager
