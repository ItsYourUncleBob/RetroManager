#include "Identify/DatCharReader.h"

namespace RetroManager
{

namespace
{
constexpr std::size_t BlockSize = 256 * 1024;
}

DatCharReader::DatCharReader(const std::filesystem::path& file) : m_stream(file, std::ios::binary)
{
    m_open = m_stream.is_open();
    if (m_open)
    {
        m_block.resize(BlockSize);
        m_data = m_block.data();
        Refill();
    }
}

DatCharReader::DatCharReader(std::string_view text) : m_data(text.data()), m_length(text.size()), m_open(true), m_memory(true)
{
}

bool DatCharReader::Refill()
{
    if (m_memory || !m_open)
        return false;
    m_consumed += m_length;
    m_pos = 0;
    m_length = 0;
    if (m_stream.eof())
        return false;
    m_stream.read(m_block.data(), static_cast<std::streamsize>(m_block.size()));
    const std::streamsize got = m_stream.gcount();
    if (got <= 0)
    {
        if (m_stream.bad())
            m_failed = true;
        return false;
    }
    m_length = static_cast<std::size_t>(got);
    return true;
}

} // namespace RetroManager
