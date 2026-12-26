#include "ImageTool/StreamSink.h"

#include <ostream>

namespace RetroManager
{

std::expected<void, GenericData::Error> StreamSink::Write(std::span<const std::byte> block)
{
    m_stream.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(block.size()));
    if (!m_stream)
        return std::unexpected(GenericData::Error("cannot write to standard output (closed?)"));
    if (m_counter != nullptr)
        m_counter->fetch_add(block.size());
    return {};
}

} // namespace RetroManager
