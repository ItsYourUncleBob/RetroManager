#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

#include "Bios/BiosList.h"
#include "Error.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Reads the console BIOS list of a Batocera share: the text file bios/readme.txt. Its shape:
//
//   Example Console:
//   0123456789abcdef0123456789abcdef bios/example_bios.bin
//    bios/folder/optional_file.rom
//
//   Another System:
//   ...
//
// A heading ends with a colon and starts in column one. Below it, a line is `<32 hex digits> <path>` (the same path may come again with
// another accepted MD5 value) or a path after a leading space (a file with no known hash). A blank line ends the system. Tolerant: CR LF,
// a byte order mark, spaces at the end of a line; anything else is kept as a note.
class BiosListReader
{
public:
    BiosListReader() = delete;

    // Where the list is in a source.
    static constexpr std::string_view SharePath = "/bios/readme.txt";
    // The largest list read (the real ones are some tens of KB).
    static constexpr std::uint64_t MaxBytes = 8ull * 1024 * 1024;

    [[nodiscard]] static BiosList Parse(std::string_view text);
    // The list of a source: nothing when it has no bios/readme.txt, an Error when it has one that cannot be read.
    [[nodiscard]] static std::expected<std::optional<BiosList>, GenericData::Error> ReadFrom(const FileSource& source);
};

} // namespace RetroManager
