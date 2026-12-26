#include "ImageTool/ExtractSink.h"

namespace RetroManager
{

std::expected<void, GenericData::Error> ExtractSink::Write(std::span<const std::byte> block)
{
    if (const std::expected<void, GenericData::Error> hashed = m_hash.Write(block); !hashed)
        return hashed;
    if (m_file != nullptr)
        return m_file->Write(block);
    return {};
}

} // namespace RetroManager
