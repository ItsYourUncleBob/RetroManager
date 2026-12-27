#pragma once

#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "Error.h"
#include "Export/ExportDestinationFile.h"

namespace RetroManager
{

// What the planner may ask about the destination: what is at a path, and the text of a game list. Paths are relative to the destination
// root, clean, with '/'. Read only. The planner never writes; a test supplies an in-memory view.
class ExportDestinationView
{
public:
    virtual ~ExportDestinationView() = default;

    [[nodiscard]] virtual ExportDestinationFile Find(std::string_view path) const = 0;
    // The whole file as text; nothing when there is no such file; an Error when it exists and cannot be read.
    [[nodiscard]] virtual std::expected<std::optional<std::string>, GenericData::Error> ReadText(std::string_view path) const = 0;
};

} // namespace RetroManager
