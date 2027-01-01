#pragma once

#include <atomic>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include "Error.h"
#include "Hashing/RomHashResult.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// The hashes of a file of a source (the image, or the collection folder) as the merge compares them.
class MergeHash
{
public:
    MergeHash() = delete;

    // Whether the content of a game that is this one file says which game it is. Not when the file is empty or only names other
    // files (.m3u .cue .gdi .scummvm .svm .daphne): different games have equal ones.
    [[nodiscard]] static bool IdentifiesGame(std::string_view path, std::uint64_t size);

    // By content: a one-file zip by the file in it (RomHasher). With `raw` the file itself.
    [[nodiscard]] static std::expected<RomHashResult, GenericData::Error> Of(const FileSource& source, std::string_view path, bool raw,
                                                                             const std::atomic<bool>* cancel = nullptr,
                                                                             std::atomic<std::uint64_t>* bytesDone = nullptr);
};

} // namespace RetroManager
