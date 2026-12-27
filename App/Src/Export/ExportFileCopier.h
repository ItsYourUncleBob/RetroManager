#pragma once

#include <atomic>
#include <cstdint>

#include "Export/ExportCopyOutcome.h"
#include "Export/ExportCopyRequest.h"

namespace RetroManager
{

// Copies one file from a source to the destination, safely (the same mechanism as FileExtractor: StagedFile, ExportFileSink, ExtractSink):
//  - the bytes go to "<name>.part-<random>" beside the target, in blocks, with sequential reads from the source;
//  - the number of bytes must be the one the plan expected; with `verify` the written file is read back and must have the hashes of the
//    bytes that were read from the source;
//  - the modification time is set to the source's, then the part file is renamed to the target (an atomic replace);
//  - a Cancel (the flag), a read or write error or a failed check deletes the part file; a target that was there is never touched until
//    the rename.
// Nothing is ever written to a source. Any thread; the source must be one this thread may read (see Docs/Design/Export.md: one reader per
// worker).
class ExportFileCopier
{
public:
    ExportFileCopier() = delete;

    // `bytesDone` (may be null) is advanced by the bytes written.
    [[nodiscard]] static ExportCopyOutcome Copy(const ExportCopyRequest& request, const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone);

    // The bytes read from the source in one block.
    static constexpr std::size_t BlockSize = 4 * 1024 * 1024;
};

} // namespace RetroManager
