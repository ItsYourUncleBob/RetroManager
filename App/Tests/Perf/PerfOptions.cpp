#include "Perf/PerfOptions.h"

#include <charconv>
#include <string_view>

namespace RetroManagerPerf
{

namespace
{

bool ReadInt(std::string_view text, int& out)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc() && end == text.data() + text.size() && out >= 0;
}

} // namespace

std::string PerfOptions::Usage()
{
    return "usage: RetroManagerPerf [--systems N] [--games N] [--media N] [--scraped-games N] [--keep] [--breakdown] [--assets <folder>]";
}

std::expected<PerfOptions, std::string> PerfOptions::Parse(int argc, char** argv)
{
    PerfOptions options;
#ifdef RETRO_ASSETS_DIR
    options.assets = RETRO_ASSETS_DIR;
#endif
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (arg == "--keep")
            options.keep = true;
        else if (arg == "--breakdown")
            options.breakdown = true;
        else if (arg == "--systems" && hasValue)
        {
            if (!ReadInt(argv[++i], options.systems))
                return std::unexpected("--systems needs a number");
        }
        else if (arg == "--games" && hasValue)
        {
            if (!ReadInt(argv[++i], options.games))
                return std::unexpected("--games needs a number");
        }
        else if (arg == "--media" && hasValue)
        {
            if (!ReadInt(argv[++i], options.media))
                return std::unexpected("--media needs a number");
        }
        else if (arg == "--scraped-games" && hasValue)
        {
            if (!ReadInt(argv[++i], options.scrapedGames))
                return std::unexpected("--scraped-games needs a number");
        }
        else if (arg == "--assets" && hasValue)
            options.assets = argv[++i];
        else if (arg == "--phase-load" && hasValue)
        {
            options.phase = PerfPhase::LoadChange;
            options.folder = argv[++i];
        }
        else
            return std::unexpected("unknown or incomplete argument '" + std::string(arg) + "'; " + Usage());
    }
    return options;
}

} // namespace RetroManagerPerf
