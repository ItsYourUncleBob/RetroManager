#pragma once

#include <atomic>
#include <filesystem>
#include <string_view>

#include "ImageTool/ExtractOutcome.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Copies one file out of the image to a local file, safely:
//  - the bytes go to "<name>.part-<random>" in the target folder, hashed as they are read from the image (CRC-32, MD5, SHA-1);
//  - the written file is read again and must have the same size and hashes; only then is it renamed to its name;
//  - a target that exists with the same size and hashes is left alone (Present: this is how an interrupted run is resumed); one with
//    other content, or a folder, is never touched (Conflict);
//  - on Ctrl+C (the cancel flag), a read or write error or a failed check the partial file is deleted.
// Nothing is ever written to the image. `imagePath` is only used to refuse a target that is the image file itself.
class FileExtractor
{
public:
    FileExtractor() = delete;

    // `bytesDone` (may be null) is advanced by the bytes read from the image. The destination's folder is created when needed.
    [[nodiscard]] static ExtractOutcome Extract(const FileSource& source, std::string_view sharePath, const std::filesystem::path& destination,
                                                const std::filesystem::path& imagePath, const std::atomic<bool>* cancel,
                                                std::atomic<std::uint64_t>* bytesDone);

    // The bytes read from the image in one block.
    static constexpr std::size_t BlockSize = 4 * 1024 * 1024;
};

} // namespace RetroManager
