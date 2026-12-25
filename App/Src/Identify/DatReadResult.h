#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace RetroManager
{

// What reading one DAT file found.
struct DatReadResult
{
    enum class Form
    {
        // Not a DAT file (an empty file, another XML document, text that is neither form).
        Unknown,
        // Logiqx XML (No-Intro, Redump, MAME).
        LogiqxXml,
        // The clrmamepro text form (the libretro database).
        ClrMamePro
    };

    Form form = Form::Unknown;
    // The name in the header; empty when there is none.
    std::string headerName;
    // Entries given to the sink, and the ROMs in them.
    std::size_t entries = 0;
    std::size_t roms = 0;
    // Entries (or the rest of the file) that could not be read and were skipped.
    std::size_t malformed = 0;
    // The file could not be opened or read.
    bool unreadable = false;
    // Reading stopped because the cancel flag was set.
    bool cancelled = false;
    // What went wrong, first few only (the count is `malformed`).
    std::vector<std::string> problems;

    [[nodiscard]] bool IsDat() const { return form != Form::Unknown; }
};

} // namespace RetroManager
