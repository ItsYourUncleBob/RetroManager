#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <memory>

#include "Error.h"
#include "IByteSink.h"

namespace RetroManager
{

// Writes the blocks of a streamed file to a local file and counts the bytes (into `counter`, when given, for the progress of the job).
class ExportFileSink : public GenericData::IByteSink
{
public:
    // Creates (or truncates) the file; an Error when that is not possible.
    static std::expected<std::unique_ptr<ExportFileSink>, GenericData::Error> Create(const std::filesystem::path& file, std::atomic<std::uint64_t>* counter);
    ExportFileSink(const ExportFileSink&) = delete;
    ExportFileSink& operator=(const ExportFileSink&) = delete;

    std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override;
    // Flushes and closes; an Error when the data could not be written out.
    std::expected<void, GenericData::Error> Close();
    std::uint64_t BytesWritten() const { return m_written; }

private:
    ExportFileSink(std::filesystem::path file, std::atomic<std::uint64_t>* counter);

    std::ofstream m_stream;
    std::filesystem::path m_file;
    std::atomic<std::uint64_t>* m_counter;
    std::uint64_t m_written = 0;
};

} // namespace RetroManager
