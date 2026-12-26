#pragma once

#include <atomic>
#include <cstdint>

#include "Browser/ExportFileSink.h"
#include "Hashing/HashingSink.h"
#include "IByteSink.h"

namespace RetroManager
{

// Receives the blocks of a file read from the image: hashes them (so that the hashes are those of the bytes as they were read from
// the image), counts progress, stops on the cancel flag, and writes them to a file when one is given (null: only hashes, used to
// compare with a file that is already there).
class ExtractSink : public GenericData::IByteSink
{
public:
    ExtractSink(ExportFileSink* file, const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone, std::uint64_t size)
        : m_file(file), m_hash(cancel, bytesDone, size)
    {
    }

    [[nodiscard]] std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override;
    GenericData::HashResult Result() const { return m_hash.Result(); }

private:
    ExportFileSink* m_file;
    HashingSink m_hash;
};

} // namespace RetroManager
