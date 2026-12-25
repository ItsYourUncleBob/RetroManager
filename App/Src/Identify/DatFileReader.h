#pragma once

#include <atomic>
#include <filesystem>
#include <string_view>

#include "Identify/DatEntrySink.h"
#include "Identify/DatReadResult.h"

namespace RetroManager
{

// Reads a DAT file in either form and hands its entries to a sink, one at a time. The form is found from the content (a first character
// '<' is Logiqx XML, anything else is tried as the clrmamepro text form), never from the extension. Never throws; a file that cannot be
// opened is `unreadable`, one that is neither form has `IsDat()` false.
//
// Safe from several threads, each with its own call.
class DatFileReader
{
public:
    DatFileReader() = delete;

    [[nodiscard]] static DatReadResult Read(const std::filesystem::path& file, DatEntrySink& sink, const std::atomic<bool>* cancel = nullptr);
    // The same for a text in memory (tests).
    [[nodiscard]] static DatReadResult ReadText(std::string_view text, DatEntrySink& sink, const std::atomic<bool>* cancel = nullptr);

private:
    [[nodiscard]] static DatReadResult ReadFrom(class DatCharReader& input, DatEntrySink& sink, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
