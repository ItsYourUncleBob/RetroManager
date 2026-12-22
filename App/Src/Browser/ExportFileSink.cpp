#include "Browser/ExportFileSink.h"

#include "Path.h"

namespace RetroManager
{

using GenericData::Error;

ExportFileSink::ExportFileSink(std::filesystem::path file, std::atomic<std::uint64_t>* counter) : m_file(std::move(file)), m_counter(counter) {}

std::expected<std::unique_ptr<ExportFileSink>, Error> ExportFileSink::Create(const std::filesystem::path& file, std::atomic<std::uint64_t>* counter)
{
    std::unique_ptr<ExportFileSink> sink(new ExportFileSink(file, counter));
    sink->m_stream.open(file, std::ios::binary | std::ios::trunc);
    if (!sink->m_stream)
        return std::unexpected(Error("cannot create '" + GenericData::Path::ToUtf8(file) + "'"));
    return sink;
}

std::expected<void, Error> ExportFileSink::Write(std::span<const std::byte> block)
{
    if (block.empty())
        return {};
    m_stream.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(block.size()));
    if (!m_stream)
        return std::unexpected(Error("cannot write to '" + GenericData::Path::ToUtf8(m_file) + "' (disk full?)"));
    m_written += block.size();
    if (m_counter != nullptr)
        m_counter->fetch_add(block.size());
    return {};
}

std::expected<void, Error> ExportFileSink::Close()
{
    if (!m_stream.is_open())
        return {};
    m_stream.close();
    if (!m_stream)
        return std::unexpected(Error("cannot finish writing '" + GenericData::Path::ToUtf8(m_file) + "'"));
    return {};
}

} // namespace RetroManager
