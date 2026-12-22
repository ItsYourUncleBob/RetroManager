#pragma once

#include <string>

namespace RetroManager
{

// Something that went wrong with one source (or one system of it) without stopping the import.
struct ImportProblem
{
    // The item name of the source; empty when the problem is not about one.
    std::string source;
    // The folder name of the system; empty when the problem is about the whole source.
    std::string system;
    std::string message;

    [[nodiscard]] std::string Text() const
    {
        std::string text;
        if (!source.empty())
            text += source + ": ";
        if (!system.empty())
            text += system + ": ";
        return text + message;
    }
};

} // namespace RetroManager
