#include "Scraper/Scrape/ScrapeFileCheck.h"

#include <fstream>
#include <string>

#include "Scraper/Scrape/ScrapeImageCheck.h"

namespace RetroManager
{

namespace
{

std::string ReadLeading(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::string bytes(ScrapeFileCheck::LeadingBytes, '\0');
    if (!in)
        return {};
    in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    bytes.resize(static_cast<std::size_t>(in.gcount()));
    return bytes;
}

} // namespace

bool ScrapeFileCheck::LooksValid(MediaKind kind, std::string_view leading)
{
    if (leading.size() < 12)
        return false;
    switch (kind)
    {
    case MediaKind::Video:
        return leading.substr(4, 4) == "ftyp" || leading.starts_with(std::string_view("\x1a\x45\xdf\xa3", 4)) ||
               (leading.starts_with("RIFF") && leading.substr(8, 4) == "AVI ");
    case MediaKind::Document:
        return leading.substr(0, LeadingBytes).find("%PDF-") != std::string_view::npos;
    case MediaKind::Picture:
        break;
    }
    return false;
}

bool ScrapeFileCheck::FileLooksValid(MediaKind kind, const std::filesystem::path& file, std::uint64_t& size)
{
    size = 0;
    std::error_code code;
    if (!std::filesystem::is_regular_file(file, code))
        return false;
    size = std::filesystem::file_size(file, code);
    if (code || size == 0)
    {
        size = 0;
        return false;
    }
    return LooksValid(kind, ReadLeading(file));
}

bool ScrapeFileCheck::IsNoMedia(const std::filesystem::path& file)
{
    std::error_code code;
    const std::uintmax_t size = std::filesystem::file_size(file, code);
    if (code || size == 0 || size >= 64)
        return false;
    return ScrapeImageCheck::IsNoMediaSentinel(ReadLeading(file));
}

} // namespace RetroManager
