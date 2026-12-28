#include "Views/RetroMixThumbnailLoader.h"

#include <fstream>

#include "GDPngEncoder.h"
#include "Imaging/MixCompositor.h"

namespace RetroManager
{

using namespace GenericData;

std::string RetroMixThumbnailLoader::KeyOf(const std::string& tag)
{
    return "mix:" + tag;
}

RetroMixThumbnailLoader::RetroMixThumbnailLoader(std::filesystem::path file) : m_file(std::move(file)) {}

RetroMixThumbnailLoader::RetroMixThumbnailLoader(std::shared_ptr<const MixPlan> plan) : m_plan(std::move(plan)) {}

std::expected<std::vector<std::byte>, Error> RetroMixThumbnailLoader::LoadBytes(const std::string& key)
{
    (void)key;
    if (m_plan != nullptr)
    {
        auto composed = MixCompositor::Compose(*m_plan);
        if (!composed)
            return std::unexpected(composed.error());
        return GDPngEncoder::Encode(*composed->image);
    }
    std::ifstream in(m_file, std::ios::binary);
    if (!in)
        return std::unexpected(Error("The generated picture cannot be read", m_file));
    std::vector<char> text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
        bytes[i] = static_cast<std::byte>(text[i]);
    return bytes;
}

} // namespace RetroManager
