#include "Export/StagedFile.h"

#include <format>
#include <mutex>
#include <random>

namespace RetroManager
{

std::filesystem::path StagedFile::TemporaryPathFor(const std::filesystem::path& target)
{
    static std::mutex s_mutex;
    static std::mt19937_64 s_generator{std::random_device{}()};
    std::uint32_t value = 0;
    {
        const std::lock_guard<std::mutex> lock(s_mutex);
        value = static_cast<std::uint32_t>(s_generator());
    }
    std::filesystem::path temporary = target;
    temporary += std::format(".part-{:08x}", value);
    return temporary;
}

bool StagedFile::IsTemporaryName(const std::filesystem::path& name)
{
    const std::string text = name.filename().string();
    const std::size_t marker = text.rfind(".part-");
    return marker != std::string::npos && text.size() - marker == 6 + 8;
}

} // namespace RetroManager
