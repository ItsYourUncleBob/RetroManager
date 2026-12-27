#pragma once

#include <string>

namespace RetroManager
{

// A file or step of an export that did not work, and why.
struct ExportFailure
{
    // The path at the destination (or the step: "the manifest").
    std::string path;
    std::string message;

    [[nodiscard]] std::string Text() const { return path + ": " + message; }
};

} // namespace RetroManager
