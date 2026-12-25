#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>

namespace RetroManager
{

// Bytes of a file (read in blocks) or of a text in memory, one at a time. What the DAT readers read through, so that a 250 MB DAT is
// never in memory whole.
class DatCharReader
{
public:
    // Opens the file; IsOpen is false when that fails. The first block is read at once.
    explicit DatCharReader(const std::filesystem::path& file);
    // Reads a text that outlives the reader.
    explicit DatCharReader(std::string_view text);

    bool IsOpen() const { return m_open; }
    // The next byte (0..255) or -1 at the end; -2 when a block could not be read (then the end follows).
    int Get()
    {
        if (m_pos >= m_length && !Refill())
            return m_failed ? -2 : -1;
        return static_cast<unsigned char>(m_data[m_pos++]);
    }
    int Peek()
    {
        if (m_pos >= m_length && !Refill())
            return m_failed ? -2 : -1;
        return static_cast<unsigned char>(m_data[m_pos]);
    }
    // Bytes consumed so far.
    std::uint64_t Position() const { return m_consumed + m_pos; }
    bool Failed() const { return m_failed; }

private:
    bool Refill();

    std::ifstream m_stream;
    std::vector<char> m_block;
    const char* m_data = nullptr;
    std::size_t m_pos = 0;
    std::size_t m_length = 0;
    std::uint64_t m_consumed = 0;
    bool m_open = false;
    bool m_failed = false;
    bool m_memory = false;
};

} // namespace RetroManager
