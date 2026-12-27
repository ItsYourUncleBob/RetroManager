#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

#include "Identify/DatCharReader.h"
#include "GameNames/LaunchBoxRecordSink.h"

namespace RetroManager
{

// How a read ended.
struct LaunchBoxReadResult
{
    std::size_t records = 0;
    bool cancelled = false;
    // The file could not be read (a block failed) or ended inside a tag.
    bool damaged = false;
    std::string problem;
};

// Reads a LaunchBox data file (Metadata.xml, Files.xml: a root element holding flat records of simple elements) as a stream: a small scanner
// over the bytes, never a document in memory (Metadata.xml is about 500 MB). It knows comments, processing instructions, CDATA, the five
// entities and numeric references, and ignores attributes. Records nested deeper than records and fields are skipped.
class LaunchBoxRecordReader
{
public:
    LaunchBoxRecordReader() = delete;

    // `bytesRead` (optional) is set to `bytesBase` plus the bytes consumed, every megabyte or so (progress for a caller that reads several files).
    static LaunchBoxReadResult Read(DatCharReader& input, LaunchBoxRecordSink& sink, const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesRead = nullptr,
                                    std::uint64_t bytesBase = 0);
};

} // namespace RetroManager
